#include "Runner.h"

#include "core/Settings.h"

#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>

namespace {

struct TerminalSpec
{
    const char *program;
    QStringList prefix; // arguments placed before "bash -c <cmd>"
};

const QList<TerminalSpec> &knownTerminals()
{
    static const QList<TerminalSpec> t = {
        {"konsole", {QStringLiteral("--hide-menubar"), QStringLiteral("-e")}},
        {"gnome-terminal", {QStringLiteral("--wait"), QStringLiteral("--")}},
        {"kgx", {QStringLiteral("--")}},
        {"ptyxis", {QStringLiteral("--")}},
        {"kitty", {}},
        {"alacritty", {QStringLiteral("-e")}},
        {"wezterm", {QStringLiteral("start"), QStringLiteral("--")}},
        {"foot", {}},
        {"ghostty", {QStringLiteral("-e")}},
        {"xfce4-terminal", {QStringLiteral("-x")}},
        {"mate-terminal", {QStringLiteral("-x")}},
        {"lxterminal", {QStringLiteral("-e")}},
        {"tilix", {QStringLiteral("-e")}},
        {"terminator", {QStringLiteral("-x")}},
        {"xterm", {QStringLiteral("-e")}},
    };
    return t;
}

} // namespace

Runner::Runner(QObject *parent)
    : QObject(parent)
{
}

QString Runner::shellQuote(const QString &s)
{
    QString out = s;
    out.replace(u'\'', QStringLiteral("'\\''"));
    return u'\'' + out + u'\'';
}

QStringList Runner::terminalCommand()
{
    const QString pref = Settings::str(QStringLiteral("debug/terminal"));
    auto specFor = [](const QString &name) -> QStringList {
        for (const auto &t : knownTerminals())
            if (name == QLatin1String(t.program))
                return QStringList{name} + t.prefix;
        return {name, QStringLiteral("-e")};
    };
    if (!pref.isEmpty() && pref != u"auto" && pref != u"none") {
        if (!QStandardPaths::findExecutable(pref).isEmpty())
            return specFor(pref);
    }
    if (pref == u"none")
        return {};
    const QByteArray envTerm = qgetenv("TERMINAL");
    if (!envTerm.isEmpty() && !QStandardPaths::findExecutable(QString::fromLocal8Bit(envTerm)).isEmpty())
        return specFor(QString::fromLocal8Bit(envTerm));
    for (const auto &t : knownTerminals())
        if (!QStandardPaths::findExecutable(QLatin1String(t.program)).isEmpty())
            return QStringList{QLatin1String(t.program)} + t.prefix;
    return {};
}

bool Runner::launchInTerminal(const QString &shellCommand, const QString &workingDir, qint64 *pid)
{
    QStringList term = terminalCommand();
    if (term.isEmpty())
        return false;
    const QString program = term.takeFirst();
    term << QStringLiteral("bash") << QStringLiteral("-c") << shellCommand;
    return QProcess::startDetached(program, term, workingDir, pid);
}

void Runner::run(const QString &program, const QString &arguments, const QString &workingDir)
{
    if (!QFileInfo::exists(program)) {
        emit output(tr("Unable to start program '%1'. The system cannot find the file specified.").arg(program));
        return;
    }
    const QString cmd = shellQuote(program) + (arguments.isEmpty() ? QString() : u' ' + arguments);
    const QString script = QStringLiteral(
        "%1; code=$?; echo; echo \"%2 (process $$) exited with code $code.\"; "
        "printf 'Press any key to close this window . . .'; read -rsn1")
        .arg(cmd, program);
    if (launchInTerminal(script, workingDir))
        return;

    // No terminal emulator: run and capture into the Output window.
    auto *proc = new QProcess(this);
    proc->setProcessChannelMode(QProcess::MergedChannels);
    proc->setWorkingDirectory(workingDir);
    connect(proc, &QProcess::readyRead, this, [this, proc] {
        emit output(QString::fromLocal8Bit(proc->readAll()));
    });
    connect(proc, &QProcess::finished, this, [this, proc, program](int code) {
        emit output(tr("\n%1 exited with code %2.").arg(program).arg(code));
        emit finished(code);
        proc->deleteLater();
    });
    connect(proc, &QProcess::errorOccurred, this, [this, proc, program](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart)
            return;
        emit output(tr("Unable to start program '%1'.\n%2").arg(program, proc->errorString()));
        emit finished(-1);
        proc->deleteLater();
    });
    // Not startCommand(cmd): cmd is quoted for a POSIX shell, which
    // QProcess::splitCommand does not understand.
    proc->start(program, QProcess::splitCommand(arguments));
}
