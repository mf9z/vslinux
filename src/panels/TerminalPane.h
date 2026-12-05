#pragma once

#include <QPointer>
#include <QStringList>
#include <QWidget>

class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QProcess;

// "Developer Shell" tool window: a line-oriented bash session rooted in the
// solution directory. Commands run in a persistent shell so `cd` and exported
// variables stick, and the prompt tracks the working directory.
class TerminalPane : public QWidget
{
    Q_OBJECT
public:
    explicit TerminalPane(QWidget *parent = nullptr);
    ~TerminalPane() override;

    void setWorkingDirectory(const QString &dir);
    void runCommand(const QString &command);

protected:
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    void startShell();
    void appendOutput(const QString &text);
    void updatePrompt();

    QPlainTextEdit *m_output;
    QLineEdit *m_input;
    QLabel *m_prompt;
    QPointer<QProcess> m_shell;
    QString m_cwd;
    QStringList m_history;
    int m_historyPos = -1;
    QByteArray m_buffer;
};
