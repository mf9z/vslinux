#pragma once

#include <QObject>
#include <QStringList>

#include <functional>

class QProcess;

// Keeps an install made by scripts/install.sh up to date, the way Visual
// Studio's updater does: it fetches the git checkout the app was built from,
// and when the branch on GitHub has new commits it fast-forwards, rebuilds at
// low priority and reinstalls, all in the background. The new version starts
// the next time the app does ("Restart to update").
class Updater : public QObject
{
    Q_OBJECT
public:
    enum class State { Disabled, Idle, Checking, UpToDate, Available, Installing, Ready, Failed };
    Q_ENUM(State)

    // One install step: a command, or (when `action` is set) a C++ step that
    // returns false and sets *error on failure.
    struct Step
    {
        QStringList command;
        std::function<bool(QString *error)> action;
        QString label;
    };

    struct Config
    {
        QString sourceDir;     // git checkout the app was built from
        QString branch = QStringLiteral("main");
        QString runningCommit; // commit of the running binary
        QList<Step> installSteps; // run after the fast-forward
        QString restartProgram;   // launched by restart()
    };

    // Configured from the build (VSL_UPDATER); Disabled in a plain dev build.
    explicit Updater(QObject *parent = nullptr);
    explicit Updater(const Config &config, QObject *parent = nullptr);

    static bool builtIn();
    static QString buildCommit(); // full hash of the running binary, or empty

    State state() const { return m_state; }
    int pendingCommits() const { return m_pending; }
    QString statusText() const;
    QString error() const { return m_error; }

public slots:
    void check(bool installIfAvailable);
    void install();
    // Starts the new version once the app has quit. Returns false if the
    // window refused to close (unsaved changes, cancelled).
    bool restart(QWidget *mainWindow, const QStringList &arguments = {});

signals:
    void stateChanged(Updater::State state);
    void output(const QString &text);

private:
    void setState(State s);
    void fail(const QString &message);
    QString git(const QStringList &args, bool *ok = nullptr) const;
    void runSteps(QList<Step> steps, std::function<void()> done);

    Config m_config;
    State m_state = State::Idle;
    int m_pending = 0;
    QString m_error;
    QProcess *m_proc = nullptr;
};
