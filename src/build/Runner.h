#pragma once

#include <QObject>
#include <QStringList>

class QProcess;

// Launches built programs ("Start Without Debugging", Ctrl+F5) in an external
// terminal emulator with a VS-style "Press any key to close" prompt, falling
// back to the Output window when no terminal emulator is installed.
class Runner : public QObject
{
    Q_OBJECT
public:
    explicit Runner(QObject *parent = nullptr);

    void run(const QString &program, const QString &arguments, const QString &workingDir);

    // Detects an installed terminal emulator; returns {program, args-before-command}.
    static QStringList terminalCommand();
    // Wraps a shell command line in a terminal invocation.
    static bool launchInTerminal(const QString &shellCommand, const QString &workingDir, qint64 *pid = nullptr);
    static QString shellQuote(const QString &s);

signals:
    void output(const QString &text);
    void finished(int exitCode);
};
