#pragma once

#include "GdbMiParser.h"

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QVector>
#include <functional>

class QProcess;
class QTimer;

struct StackFrame
{
    int level = 0;
    QString function;
    QString file;   // absolute ("fullname") when available
    int line = 0;
    QString address;
    QString module; // shared object for frames without source
};

struct Variable
{
    QString name;
    QString value;
    QString type;
};

// Drives GDB through its machine interface (MI2). The debuggee gets its own
// terminal window (like the VS console host) via `-inferior-tty-set`, so
// std::cin works while debugging.
class Debugger : public QObject
{
    Q_OBJECT
public:
    enum class State { NotRunning, Starting, Running, Paused };
    Q_ENUM(State)

    explicit Debugger(QObject *parent = nullptr);
    ~Debugger() override;

    State state() const { return m_state; }
    bool isActive() const { return m_state != State::NotRunning; }

    // breakAtMain stops at main() regardless of the debug/breakOnEntry setting
    // (used by F10/F11 when nothing is running, like VS).
    void start(const QString &program, const QString &arguments, const QString &workingDir, bool breakAtMain = false);
    void stop();
    void continueExecution();
    void pause();
    void stepOver();
    void stepInto();
    void stepOut();
    void runToCursor(const QString &file, int line);
    void selectFrame(int level);
    void evaluate(const QString &expression, std::function<void(bool ok, const QString &value)> callback);

    const QVector<StackFrame> &callStack() const { return m_frames; }
    int currentFrame() const { return m_currentFrame; }

signals:
    void stateChanged(Debugger::State state);
    void locationChanged(const QString &file, int line); // empty file = clear
    void exceptionRaised(const QString &title, const QString &details);
    void callStackUpdated(const QVector<StackFrame> &frames, int current);
    void localsUpdated(const QVector<Variable> &locals);
    void refreshWatches();
    void output(const QString &text);        // Debug pane of the Output window
    void programOutput(const QString &text); // inferior stdout when no console
    void exited(int code);

private:
    using Callback = std::function<void(const MiRecord &)>;
    void send(const QString &command, Callback cb = {});
    void onReadyRead();
    void handleRecord(const MiRecord &r);
    void handleStopped(const MiRecord &r);
    void setState(State s);
    void launchGdb(const QString &tty);
    void syncBreakpoints();
    void insertBreakpoint(const QString &file, int line, bool enabled);
    void refreshFrameData();
    void finishSession(int exitCode, bool notify);
    void openConsole();
    void closeConsole(int exitCode);

    QPointer<QProcess> m_gdb;
    QByteArray m_buffer;
    int m_nextToken = 1;
    QHash<int, Callback> m_callbacks;
    State m_state = State::NotRunning;
    QString m_program, m_args, m_workDir;
    bool m_breakAtMain = false;
    QVector<StackFrame> m_frames;
    int m_currentFrame = 0;
    QHash<QString, int> m_bpNumbers; // "file:line" -> gdb number
    bool m_breakpointsDirty = false;
    int m_inferiorPid = 0;

    // External console handshake.
    QString m_ttyFile, m_pidFile, m_tty;
    qint64 m_consolePid = 0;
    QTimer *m_ttyPoll = nullptr;
    int m_ttyAttempts = 0;
};
