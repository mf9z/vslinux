#include "Debugger.h"
#include "BreakpointStore.h"

#include "build/Runner.h"
#include "core/Settings.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QTimer>
#include <QUuid>

#include <csignal>
#include <sys/types.h>

namespace {

QString bpKey(const QString &file, int line)
{
    return file + u':' + QString::number(line);
}

} // namespace

Debugger::Debugger(QObject *parent)
    : QObject(parent)
{
    connect(&BreakpointStore::instance(), &BreakpointStore::changed, this, [this] {
        if (m_state == State::Paused)
            syncBreakpoints();
        else if (m_state == State::Running)
            m_breakpointsDirty = true;
    });
}

Debugger::~Debugger()
{
    if (m_gdb) {
        m_gdb->disconnect();
        m_gdb->kill();
        m_gdb->waitForFinished(1000);
    }
    closeConsole(-1);
}

void Debugger::setState(State s)
{
    if (m_state == s)
        return;
    m_state = s;
    emit stateChanged(s);
}

void Debugger::start(const QString &program, const QString &arguments, const QString &workingDir, bool breakAtMain)
{
    if (isActive())
        return;
    m_breakAtMain = breakAtMain;
    m_program = program;
    m_args = arguments;
    m_workDir = workingDir;
    m_frames.clear();
    m_bpNumbers.clear();
    m_inferiorPid = 0;
    setState(State::Starting);
    if (Settings::flag(QStringLiteral("debug/externalConsole")) && !Runner::terminalCommand().isEmpty())
        openConsole();
    else
        launchGdb(QString());
}

void Debugger::openConsole()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    const QString id = QUuid::createUuid().toString(QUuid::Id128).left(12);
    m_ttyFile = dir + QStringLiteral("/novastudio-tty-") + id;
    m_pidFile = dir + QStringLiteral("/novastudio-pid-") + id;
    // The console shell parks in a sleep loop so the debuggee owns stdin.
    // SIGUSR1 = "session over": wait for a key like the VS console host.
    const QString script = QStringLiteral(
        "printf '\\033]0;%3\\007'; echo $$ > %2; tty > %1.tmp && mv %1.tmp %1; "
        "trap 'printf \"Press any key to close this window . . .\"; read -rsn1; exit 0' USR1; "
        "trap 'exit 0' TERM HUP; while :; do sleep 3600 & wait $!; done")
        .arg(Runner::shellQuote(m_ttyFile), Runner::shellQuote(m_pidFile),
             QFileInfo(m_program).fileName().replace(u'\'', u' '));
    if (!Runner::launchInTerminal(script, m_workDir)) {
        launchGdb(QString());
        return;
    }
    if (!m_ttyPoll) {
        m_ttyPoll = new QTimer(this);
        m_ttyPoll->setInterval(50);
        connect(m_ttyPoll, &QTimer::timeout, this, [this] {
            QFile f(m_ttyFile);
            if (f.exists() && f.open(QIODevice::ReadOnly)) {
                m_tty = QString::fromLocal8Bit(f.readAll()).trimmed();
                f.close();
                QFile::remove(m_ttyFile);
                QFile pf(m_pidFile);
                if (pf.open(QIODevice::ReadOnly))
                    m_consolePid = pf.readAll().trimmed().toLongLong();
                pf.close();
                QFile::remove(m_pidFile);
                m_ttyPoll->stop();
                launchGdb(m_tty.startsWith(u'/') ? m_tty : QString());
            } else if (++m_ttyAttempts > 160) { // ~8 s
                m_ttyPoll->stop();
                emit output(tr("Could not attach a console window; program output will appear here.\n"));
                launchGdb(QString());
            }
        });
    }
    m_ttyAttempts = 0;
    m_ttyPoll->start();
}

void Debugger::closeConsole(int exitCode)
{
    if (m_consolePid <= 0)
        return;
    if (!m_tty.isEmpty() && exitCode != -1) {
        QFile tty(m_tty);
        if (tty.open(QIODevice::WriteOnly)) {
            tty.write(QStringLiteral("\n%1 (process %2) exited with code %3.\n")
                          .arg(m_program).arg(m_inferiorPid).arg(exitCode).toLocal8Bit());
            tty.close();
        }
    }
    const bool keepOpen = exitCode != -1 && !Settings::flag(QStringLiteral("debug/closeConsoleOnExit"));
    ::kill(pid_t(m_consolePid), keepOpen ? SIGUSR1 : SIGTERM);
    m_consolePid = 0;
    m_tty.clear();
}

void Debugger::launchGdb(const QString &tty)
{
    auto *gdb = new QProcess(this);
    m_gdb = gdb;
    m_buffer.clear();
    m_callbacks.clear();
    gdb->setWorkingDirectory(m_workDir);
    gdb->setProcessChannelMode(QProcess::SeparateChannels);
    connect(gdb, &QProcess::readyReadStandardOutput, this, &Debugger::onReadyRead);
    connect(gdb, &QProcess::readyReadStandardError, this, [this, gdb] {
        emit output(QString::fromLocal8Bit(gdb->readAllStandardError()));
    });
    connect(gdb, &QProcess::finished, this, [this, gdb](int code) {
        if (gdb != m_gdb)
            return;
        if (m_state != State::NotRunning)
            finishSession(code, false);
        gdb->deleteLater();
    });
    connect(gdb, &QProcess::errorOccurred, this, [this, gdb](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            emit output(tr("Unable to start the debugger '%1'. Install gdb or set its path in Tools > Options > Debugging.\n")
                            .arg(gdb->program()));
            finishSession(-1, false);
        }
    });

    const QString gdbPath = Settings::str(QStringLiteral("debug/gdb"));
    emit output(tr("Starting GDB session for '%1'...\n").arg(m_program));
    gdb->start(gdbPath, {QStringLiteral("--interpreter=mi2"), QStringLiteral("-q")});

    send(QStringLiteral("-gdb-set mi-async on"));
    send(QStringLiteral("-gdb-set confirm off"));
    send(QStringLiteral("-gdb-set print elements 200"));
    send(QStringLiteral("-gdb-set print object on"));
    if (Settings::flag(QStringLiteral("debug/prettyPrinting")))
        send(QStringLiteral("-enable-pretty-printing"));
    send(QStringLiteral("-file-exec-and-symbols ") + GdbMiParser::escape(m_program), [this](const MiRecord &r) {
        if (r.cls == u"error") {
            emit output(tr("Error loading program: %1\n").arg(r.value(QStringLiteral("msg")).toString()));
            stop();
        }
    });
    send(QStringLiteral("-environment-cd ") + GdbMiParser::escape(m_workDir));
    if (!m_args.trimmed().isEmpty())
        send(QStringLiteral("-exec-arguments ") + m_args);
    if (!tty.isEmpty())
        send(QStringLiteral("-inferior-tty-set ") + tty);
    for (const Breakpoint &b : BreakpointStore::instance().all())
        insertBreakpoint(b.file, b.line, b.enabled);
    if (m_breakAtMain || Settings::flag(QStringLiteral("debug/breakOnEntry")))
        send(QStringLiteral("-break-insert -t main"));
    send(QStringLiteral("-exec-run"), [this](const MiRecord &r) {
        if (r.cls == u"error") {
            emit output(tr("Failed to run: %1\n").arg(r.value(QStringLiteral("msg")).toString()));
            stop();
        }
    });
}

void Debugger::send(const QString &command, Callback cb)
{
    if (!m_gdb)
        return;
    const int token = m_nextToken++;
    if (cb)
        m_callbacks.insert(token, std::move(cb));
    m_gdb->write(QString::number(token).toLatin1() + command.toUtf8() + '\n');
}

void Debugger::insertBreakpoint(const QString &file, int line, bool enabled)
{
    const QString loc = GdbMiParser::escape(file + u':' + QString::number(line));
    send(QStringLiteral("-break-insert -f ") + (enabled ? QString() : QStringLiteral("-d ")) + loc,
         [this, file, line](const MiRecord &r) {
             if (r.cls == u"done")
                 m_bpNumbers.insert(bpKey(file, line), r.value(QStringLiteral("bkpt.number")).toInt());
         });
}

void Debugger::syncBreakpoints()
{
    m_breakpointsDirty = false;
    // Delete everything we inserted and re-insert the store's current set.
    QStringList numbers;
    for (int n : std::as_const(m_bpNumbers))
        numbers << QString::number(n);
    m_bpNumbers.clear();
    if (!numbers.isEmpty())
        send(QStringLiteral("-break-delete ") + numbers.join(u' '));
    for (const Breakpoint &b : BreakpointStore::instance().all())
        insertBreakpoint(b.file, b.line, b.enabled);
}

void Debugger::onReadyRead()
{
    m_buffer += m_gdb->readAllStandardOutput();
    qsizetype nl;
    while ((nl = m_buffer.indexOf('\n')) >= 0) {
        const QString line = QString::fromUtf8(m_buffer.left(nl));
        m_buffer.remove(0, nl + 1);
        handleRecord(GdbMiParser::parse(line));
    }
}

void Debugger::handleRecord(const MiRecord &r)
{
    switch (r.kind) {
    case MiRecord::Kind::Result: {
        if (r.cls == u"running")
            setState(State::Running);
        auto cb = m_callbacks.take(r.token);
        if (cb)
            cb(r);
        else if (r.cls == u"error")
            emit output(r.value(QStringLiteral("msg")).toString() + u'\n');
        break;
    }
    case MiRecord::Kind::ExecAsync:
        if (r.cls == u"running") {
            setState(State::Running);
            emit locationChanged(QString(), 0);
        } else if (r.cls == u"stopped") {
            handleStopped(r);
        }
        break;
    case MiRecord::Kind::NotifyAsync:
        if (r.cls == u"thread-group-started") {
            m_inferiorPid = r.value(QStringLiteral("pid")).toInt();
            emit output(tr("'%1' (process %2) started.\n").arg(QFileInfo(m_program).fileName()).arg(m_inferiorPid));
        } else if (r.cls == u"library-loaded") {
            emit output(tr("'%1': Loaded '%2'.\n")
                            .arg(QFileInfo(m_program).fileName(), r.value(QStringLiteral("target-name")).toString()));
        }
        break;
    case MiRecord::Kind::Console:
    case MiRecord::Kind::Log:
        emit output(r.text);
        break;
    case MiRecord::Kind::Target:
        emit programOutput(r.text);
        break;
    case MiRecord::Kind::Unknown:
        if (!r.text.isEmpty())
            emit programOutput(r.text + u'\n');
        break;
    default:
        break;
    }
}

void Debugger::handleStopped(const MiRecord &r)
{
    const QString reason = r.value(QStringLiteral("reason")).toString();
    if (reason == u"exited-normally" || reason == u"exited" || reason == u"exited-signalled") {
        int code = 0;
        if (reason == u"exited")
            code = r.value(QStringLiteral("exit-code")).toString().toInt(nullptr, 8);
        else if (reason == u"exited-signalled")
            code = 128 + 11;
        finishSession(code, true);
        return;
    }
    setState(State::Paused);
    m_currentFrame = 0;
    const QVariantMap frame = r.value(QStringLiteral("frame")).toMap();
    const QString file = frame.value(QStringLiteral("fullname")).toString();
    const int line = frame.value(QStringLiteral("line")).toInt();
    emit locationChanged(file, line);

    if (reason == u"signal-received") {
        const QString sig = r.value(QStringLiteral("signal-name")).toString();
        const QString meaning = r.value(QStringLiteral("signal-meaning")).toString();
        emit exceptionRaised(tr("Exception thrown"),
                             tr("%1 (%2) in %3.").arg(sig, meaning, frame.value(QStringLiteral("func")).toString()));
    }
    if (m_breakpointsDirty)
        syncBreakpoints();
    refreshFrameData();
}

void Debugger::refreshFrameData()
{
    send(QStringLiteral("-stack-list-frames 0 64"), [this](const MiRecord &r) {
        m_frames.clear();
        for (const QVariant &v : r.value(QStringLiteral("stack")).toList()) {
            const QVariantMap f = v.toMap().value(QStringLiteral("frame")).toMap();
            StackFrame sf;
            sf.level = f.value(QStringLiteral("level")).toInt();
            sf.function = f.value(QStringLiteral("func")).toString();
            sf.file = f.value(QStringLiteral("fullname")).toString();
            sf.line = f.value(QStringLiteral("line")).toInt();
            sf.address = f.value(QStringLiteral("addr")).toString();
            sf.module = f.value(QStringLiteral("from")).toString();
            m_frames.append(sf);
        }
        emit callStackUpdated(m_frames, m_currentFrame);
    });
    // Types come from --simple-values, full values from --all-values.
    auto types = std::make_shared<QHash<QString, QString>>();
    send(QStringLiteral("-stack-list-variables --simple-values"), [types](const MiRecord &r) {
        for (const QVariant &v : r.value(QStringLiteral("variables")).toList()) {
            const QVariantMap m = v.toMap();
            types->insert(m.value(QStringLiteral("name")).toString(), m.value(QStringLiteral("type")).toString());
        }
    });
    send(QStringLiteral("-stack-list-variables --all-values"), [this, types](const MiRecord &r) {
        QVector<Variable> vars;
        for (const QVariant &v : r.value(QStringLiteral("variables")).toList()) {
            const QVariantMap m = v.toMap();
            Variable var;
            var.name = m.value(QStringLiteral("name")).toString();
            var.value = m.value(QStringLiteral("value")).toString();
            var.type = types->value(var.name);
            vars.append(var);
        }
        emit localsUpdated(vars);
        emit refreshWatches();
    });
}

void Debugger::finishSession(int exitCode, bool notify)
{
    if (m_state == State::NotRunning)
        return;
    if (notify || exitCode >= 0)
        emit output(tr("The program '[%1] %2' has exited with code %3 (0x%4).\n")
                        .arg(m_inferiorPid).arg(QFileInfo(m_program).fileName())
                        .arg(exitCode).arg(QString::number(exitCode, 16)));
    if (m_gdb) {
        QProcess *g = m_gdb;
        m_gdb = nullptr;
        g->disconnect(this);
        g->write("-gdb-exit\n");
        if (!g->waitForFinished(300))
            g->kill();
        g->deleteLater();
    }
    if (m_ttyPoll)
        m_ttyPoll->stop();
    closeConsole(exitCode);
    m_callbacks.clear();
    m_frames.clear();
    setState(State::NotRunning);
    emit locationChanged(QString(), 0);
    emit callStackUpdated({}, 0);
    emit localsUpdated({});
    emit exited(exitCode);
}

void Debugger::stop()
{
    if (m_state == State::NotRunning)
        return;
    if (m_gdb && m_inferiorPid > 0)
        ::kill(pid_t(m_inferiorPid), SIGKILL);
    finishSession(-1, false);
}

void Debugger::continueExecution()
{
    if (m_state == State::Paused)
        send(QStringLiteral("-exec-continue"));
}

void Debugger::pause()
{
    if (m_state == State::Running)
        send(QStringLiteral("-exec-interrupt"));
}

void Debugger::stepOver()
{
    if (m_state == State::Paused)
        send(QStringLiteral("-exec-next"));
}

void Debugger::stepInto()
{
    if (m_state == State::Paused)
        send(QStringLiteral("-exec-step"));
}

void Debugger::stepOut()
{
    if (m_state == State::Paused)
        send(QStringLiteral("-exec-finish"));
}

void Debugger::runToCursor(const QString &file, int line)
{
    if (m_state == State::Paused)
        send(QStringLiteral("-exec-until ") + GdbMiParser::escape(file + u':' + QString::number(line)));
}

void Debugger::selectFrame(int level)
{
    if (m_state != State::Paused || level < 0 || level >= m_frames.size())
        return;
    m_currentFrame = level;
    send(QStringLiteral("-stack-select-frame %1").arg(level));
    const StackFrame &f = m_frames.at(level);
    emit locationChanged(f.file, f.line);
    emit callStackUpdated(m_frames, m_currentFrame);
    auto types = std::make_shared<QHash<QString, QString>>();
    send(QStringLiteral("-stack-list-variables --simple-values"), [types](const MiRecord &r) {
        for (const QVariant &v : r.value(QStringLiteral("variables")).toList()) {
            const QVariantMap m = v.toMap();
            types->insert(m.value(QStringLiteral("name")).toString(), m.value(QStringLiteral("type")).toString());
        }
    });
    send(QStringLiteral("-stack-list-variables --all-values"), [this, types](const MiRecord &r) {
        QVector<Variable> vars;
        for (const QVariant &v : r.value(QStringLiteral("variables")).toList()) {
            const QVariantMap m = v.toMap();
            vars.append({m.value(QStringLiteral("name")).toString(), m.value(QStringLiteral("value")).toString(),
                         types->value(m.value(QStringLiteral("name")).toString())});
        }
        emit localsUpdated(vars);
        emit refreshWatches();
    });
}

void Debugger::evaluate(const QString &expression, std::function<void(bool, const QString &)> callback)
{
    if (m_state != State::Paused || expression.trimmed().isEmpty()) {
        callback(false, QString());
        return;
    }
    send(QStringLiteral("-data-evaluate-expression ") + GdbMiParser::escape(expression),
         [callback](const MiRecord &r) {
             if (r.cls == u"done")
                 callback(true, r.value(QStringLiteral("value")).toString());
             else
                 callback(false, r.value(QStringLiteral("msg")).toString());
         });
}
