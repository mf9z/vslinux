#include "Updater.h"

#include "vsl_commit.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QWidget>

#ifdef VSL_UPDATER
namespace {

// Installed binary. While it is replaced it is moved to "vslinux.old": a
// running executable can be renamed, but not overwritten in place.
QString installedBinary(const QString &prefix) { return prefix + QStringLiteral("/bin/vslinux"); }

} // namespace
#endif

bool Updater::builtIn()
{
#ifdef VSL_UPDATER
    return true;
#else
    return false;
#endif
}

QString Updater::buildCommit() { return QStringLiteral(VSL_GIT_COMMIT); }

Updater::Updater(QObject *parent)
    : QObject(parent)
{
#ifdef VSL_UPDATER
    const QString build = QStringLiteral(VSL_BUILD_DIR);
    const QString prefix = QStringLiteral(VSL_INSTALL_PREFIX);
    const QString bin = installedBinary(prefix);
    QFile::remove(bin + QStringLiteral(".old")); // left by the previous update

    m_config.sourceDir = QStringLiteral(VSL_SOURCE_DIR);
    m_config.runningCommit = buildCommit();
    QStringList buildCmd{QStringLiteral("cmake"), QStringLiteral("--build"), build};
    if (!QStandardPaths::findExecutable(QStringLiteral("nice")).isEmpty())
        buildCmd = QStringList{QStringLiteral("nice"), QStringLiteral("-n"), QStringLiteral("15")} + buildCmd;
    m_config.installSteps.append({buildCmd, {}, tr("Building")});
    if (QFileInfo(prefix).isWritable() || QFileInfo(prefix + QStringLiteral("/bin")).isWritable()) {
        m_config.installSteps.append({{}, [bin](QString *error) {
                                          if (!QFileInfo::exists(bin))
                                              return true;
                                          QFile::remove(bin + QStringLiteral(".old"));
                                          if (QFile::rename(bin, bin + QStringLiteral(".old")))
                                              return true;
                                          *error = QObject::tr("Could not move %1 aside.").arg(bin);
                                          return false;
                                      },
                                      tr("Replacing the installed binary")});
        m_config.installSteps.append({{QStringLiteral("cmake"), QStringLiteral("--install"), build}, {}, tr("Installing")});
        m_config.restartProgram = bin;
    } else {
        m_config.restartProgram = build + QStringLiteral("/src/vslinux");
    }
#else
    m_state = State::Disabled;
#endif
}

Updater::Updater(const Config &config, QObject *parent)
    : QObject(parent)
    , m_config(config)
{
}

QString Updater::statusText() const
{
    switch (m_state) {
    case State::Disabled:
        return tr("Automatic updates are off in this build. Install with scripts/install.sh to get them.");
    case State::Idle:
        return tr("Updates have not been checked yet.");
    case State::Checking:
        return tr("Checking for updates...");
    case State::UpToDate:
        return tr("Visual Studio Linux is up to date.");
    case State::Available:
        return m_pending > 0 ? tr("An update is available (%n new commit(s)).", nullptr, m_pending)
                             : tr("An update is available.");
    case State::Installing:
        return tr("Downloading and building the update in the background...");
    case State::Ready:
        return tr("The update is ready. Restart Visual Studio Linux to use it.");
    case State::Failed:
        return tr("The update failed: %1").arg(m_error);
    }
    return {};
}

void Updater::setState(State s)
{
    if (m_state == s)
        return;
    m_state = s;
    emit stateChanged(s);
}

void Updater::fail(const QString &message)
{
    m_error = message;
    emit output(tr("Update failed: %1").arg(message));
    setState(State::Failed);
}

QString Updater::git(const QStringList &args, bool *ok) const
{
    QProcess p;
    p.start(QStringLiteral("git"), QStringList{QStringLiteral("-C"), m_config.sourceDir} + args);
    const bool done = p.waitForFinished(10000) && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
    if (ok)
        *ok = done;
    return QString::fromLocal8Bit(p.readAllStandardOutput()).trimmed();
}

void Updater::check(bool installIfAvailable)
{
    if (m_state == State::Disabled || m_state == State::Checking || m_state == State::Installing || m_state == State::Ready)
        return;
    if (!QFileInfo::exists(m_config.sourceDir + QStringLiteral("/.git"))) {
        fail(tr("%1 is not a git checkout.").arg(m_config.sourceDir));
        return;
    }
    setState(State::Checking);
    const QStringList fetch{QStringLiteral("git"), QStringLiteral("-C"), m_config.sourceDir, QStringLiteral("fetch"),
                            QStringLiteral("--quiet"), QStringLiteral("origin"), m_config.branch};
    runSteps({{fetch, {}, tr("Checking for updates")}}, [this, installIfAvailable] {
        const QString remote = QStringLiteral("origin/") + m_config.branch;
        bool ok = false;
        const QString head = git({QStringLiteral("rev-parse"), QStringLiteral("HEAD")}, &ok);
        const int behind = git({QStringLiteral("rev-list"), QStringLiteral("--count"), QStringLiteral("HEAD..") + remote}).toInt();
        if (!ok) {
            fail(tr("Could not read the source checkout at %1.").arg(m_config.sourceDir));
            return;
        }
        m_pending = behind;
        // Also stale when the checkout moved on but the binary wasn't rebuilt.
        const bool stale = !m_config.runningCommit.isEmpty() && head != m_config.runningCommit;
        if (behind == 0 && !stale) {
            setState(State::UpToDate);
            return;
        }
        emit output(behind > 0 ? tr("%n new commit(s) on %1.", nullptr, behind).arg(remote)
                               : tr("The source checkout is newer than the running version."));
        setState(State::Available);
        if (installIfAvailable)
            install();
    });
}

void Updater::install()
{
    if (m_state != State::Available && m_state != State::Failed)
        return;
    m_error.clear();
    setState(State::Installing);
    QList<Step> steps;
    if (m_pending > 0)
        steps.append({{QStringLiteral("git"), QStringLiteral("-C"), m_config.sourceDir, QStringLiteral("merge"),
                       QStringLiteral("--ff-only"), QStringLiteral("origin/") + m_config.branch},
                      {},
                      tr("Getting the new commits")});
    steps += m_config.installSteps;
    runSteps(steps, [this] {
        m_pending = 0;
        emit output(tr("Update ready. Restart Visual Studio Linux to use it."));
        setState(State::Ready);
    });
}

void Updater::runSteps(QList<Step> steps, std::function<void()> done)
{
    if (steps.isEmpty()) {
        done();
        return;
    }
    const Step step = steps.takeFirst();
    if (!step.label.isEmpty())
        emit output(step.label + QStringLiteral("..."));
    if (step.action) {
        QString error;
        if (!step.action(&error)) {
            fail(error);
            return;
        }
        runSteps(steps, done);
        return;
    }
    m_proc = new QProcess(this);
    m_proc->setProcessChannelMode(QProcess::MergedChannels);
    m_proc->setWorkingDirectory(m_config.sourceDir);
    QProcess *proc = m_proc;
    connect(proc, &QProcess::readyRead, this, [this, proc] {
        const QString text = QString::fromLocal8Bit(proc->readAll());
        for (const QString &line : text.split(u'\n', Qt::SkipEmptyParts))
            emit output(line);
    });
    connect(proc, &QProcess::errorOccurred, this, [this, proc, step](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart)
            return;
        proc->deleteLater();
        m_proc = nullptr;
        fail(tr("Could not run %1: %2").arg(step.command.value(0), proc->errorString()));
    });
    connect(proc, &QProcess::finished, this, [this, proc, step, steps, done](int code, QProcess::ExitStatus status) {
        proc->deleteLater();
        m_proc = nullptr;
        if (status != QProcess::NormalExit || code != 0) {
            fail(tr("'%1' exited with code %2.").arg(step.command.join(u' ')).arg(code));
            return;
        }
        runSteps(steps, done);
    });
    QStringList args = step.command;
    proc->start(args.takeFirst(), args);
}

bool Updater::restart(QWidget *mainWindow, const QStringList &arguments)
{
    if (m_config.restartProgram.isEmpty() || !QFileInfo::exists(m_config.restartProgram))
        return false;
    const QString program = m_config.restartProgram;
    const auto conn = connect(qApp, &QCoreApplication::aboutToQuit, this, [program, arguments] {
        QProcess::startDetached(program, arguments);
    });
    if (mainWindow && !mainWindow->close()) {
        disconnect(conn); // the user cancelled (unsaved changes)
        return false;
    }
    if (!mainWindow)
        QCoreApplication::quit();
    return true;
}
