#include "TerminalPane.h"
#include "ToolWindowHeader.h"

#include "build/DiagnosticParser.h"
#include "core/IconProvider.h"
#include "core/Settings.h"
#include "core/ThemeManager.h"

#include <QDir>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QProcess>
#include <QScrollBar>
#include <QToolBar>
#include <QVBoxLayout>

#include <csignal>

namespace {
// Record separator markers the shell prints after each command.
constexpr char kMarker = '\x1e';
} // namespace

TerminalPane::TerminalPane(QWidget *parent)
    : QWidget(parent)
    , m_cwd(QDir::homePath())
{
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);
    QToolBar *tb = ToolWindowHeader::makePaneToolbar(this);
    tb->addWidget(new QLabel(tr(" Developer Shell (bash) "), tb));
    tb->addSeparator();
    QAction *restart = tb->addAction(tr("New Session"));
    IconProvider::bind(restart, QStringLiteral("restart"));
    QAction *interrupt = tb->addAction(tr("Interrupt (Ctrl+C)"));
    IconProvider::bind(interrupt, QStringLiteral("stop"));
    QAction *clear = tb->addAction(tr("Clear"));
    IconProvider::bind(clear, QStringLiteral("clean"));
    v->addWidget(tb);

    m_output = new QPlainTextEdit(this);
    m_output->setReadOnly(true);
    m_output->setFrameShape(QFrame::NoFrame);
    m_output->setUndoRedoEnabled(false);
    m_output->setMaximumBlockCount(20000);
    v->addWidget(m_output, 1);

    auto *inputRow = new QWidget(this);
    auto *h = new QHBoxLayout(inputRow);
    h->setContentsMargins(4, 2, 4, 2);
    m_prompt = new QLabel(inputRow);
    m_input = new QLineEdit(inputRow);
    m_input->setFrame(false);
    m_input->installEventFilter(this);
    h->addWidget(m_prompt);
    h->addWidget(m_input, 1);
    v->addWidget(inputRow);

    auto applyStyle = [this, inputRow] {
        QFont f(Settings::defaultMonospaceFont());
        f.setPointSize(qMax(8, Settings::integer(QStringLiteral("editor/fontSize"))));
        m_output->setFont(f);
        m_input->setFont(f);
        m_prompt->setFont(f);
        const auto &tm = ThemeManager::instance();
        const QString bg = tm.color(QStringLiteral("editor.background")).name();
        const QString fg = tm.color(QStringLiteral("editor.text")).name();
        m_output->setStyleSheet(QStringLiteral("QPlainTextEdit { background: %1; color: %2; }").arg(bg, fg));
        inputRow->setStyleSheet(QStringLiteral("background: %1; color: %2;").arg(bg, fg));
        m_input->setStyleSheet(QStringLiteral("QLineEdit { background: %1; color: %2; border: none; }").arg(bg, fg));
        m_prompt->setStyleSheet(QStringLiteral("color: %1;").arg(tm.color(QStringLiteral("syntax.type")).name()));
    };
    applyStyle();
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, applyStyle);

    connect(m_input, &QLineEdit::returnPressed, this, [this] {
        const QString cmd = m_input->text();
        m_input->clear();
        runCommand(cmd);
    });
    connect(restart, &QAction::triggered, this, [this] {
        if (m_shell) {
            m_shell->disconnect(this);
            m_shell->kill();
            m_shell->deleteLater();
        }
        m_output->clear();
        startShell();
    });
    connect(interrupt, &QAction::triggered, this, [this] {
        if (m_shell)
            ::kill(-pid_t(m_shell->processId()), SIGINT); // whole process group
    });
    connect(clear, &QAction::triggered, m_output, &QPlainTextEdit::clear);
    updatePrompt();
}

TerminalPane::~TerminalPane()
{
    if (m_shell) {
        m_shell->disconnect(this);
        m_shell->kill();
        m_shell->waitForFinished(500);
    }
}

void TerminalPane::startShell()
{
    auto *p = new QProcess(this);
    m_shell = p;
    p->setProcessChannelMode(QProcess::MergedChannels);
    p->setWorkingDirectory(m_cwd);
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("TERM"), QStringLiteral("dumb"));
    env.insert(QStringLiteral("VSLINUX"), QStringLiteral("1"));
    p->setProcessEnvironment(env);
    // Own process group so Interrupt reaches foreground children.
    p->setChildProcessModifier([] { ::setpgid(0, 0); });
    connect(p, &QProcess::readyRead, this, [this, p] {
        m_buffer += p->readAll();
        // Split out "<RS>cwd<RS>" markers emitted after each command.
        while (true) {
            const qsizetype a = m_buffer.indexOf(kMarker);
            if (a < 0)
                break;
            const qsizetype b = m_buffer.indexOf(kMarker, a + 1);
            if (b < 0)
                break;
            appendOutput(QString::fromLocal8Bit(m_buffer.left(a)));
            m_cwd = QString::fromLocal8Bit(m_buffer.mid(a + 1, b - a - 1)).trimmed();
            m_buffer.remove(0, b + 1);
            if (m_buffer.startsWith('\n'))
                m_buffer.remove(0, 1);
            updatePrompt();
        }
        if (!m_buffer.isEmpty() && !m_buffer.contains(kMarker)) {
            appendOutput(QString::fromLocal8Bit(m_buffer));
            m_buffer.clear();
        }
    });
    connect(p, &QProcess::finished, this, [this] { appendOutput(tr("\n[shell exited]\n")); });
    p->start(QStringLiteral("bash"), {QStringLiteral("--noprofile"), QStringLiteral("--norc")});
    p->write("PS1=''; exec 2>&1\n");
    appendOutput(tr("Visual Studio Linux Developer Shell. Type commands below; gcc, gdb and make are on PATH.\n"));
}

void TerminalPane::setWorkingDirectory(const QString &dir)
{
    if (dir.isEmpty() || dir == m_cwd)
        return;
    m_cwd = dir;
    if (m_shell)
        runCommand(QStringLiteral("cd '") + QString(dir).replace(u'\'', QStringLiteral("'\\''")) + u'\'');
    updatePrompt();
}

void TerminalPane::runCommand(const QString &command)
{
    if (!m_shell)
        startShell();
    if (!command.trimmed().isEmpty()) {
        m_history.removeAll(command);
        m_history.append(command);
    }
    m_historyPos = -1;
    appendOutput(m_prompt->text() + command + u'\n');
    if (command.trimmed() == u"clear" || command.trimmed() == u"cls") {
        m_output->clear();
        return;
    }
    m_shell->write(command.toLocal8Bit() + "\nprintf '\\036%s\\036\\n' \"$PWD\"\n");
}

void TerminalPane::appendOutput(const QString &text)
{
    if (text.isEmpty())
        return;
    QTextCursor c(m_output->document());
    c.movePosition(QTextCursor::End);
    c.insertText(DiagnosticParser::stripAnsi(text));
    m_output->verticalScrollBar()->setValue(m_output->verticalScrollBar()->maximum());
}

void TerminalPane::updatePrompt()
{
    QString d = m_cwd;
    if (d.startsWith(QDir::homePath()))
        d.replace(0, QDir::homePath().size(), QStringLiteral("~"));
    m_prompt->setText(d + QStringLiteral(" $ "));
}

bool TerminalPane::eventFilter(QObject *o, QEvent *e)
{
    if (o == m_input && e->type() == QEvent::KeyPress) {
        auto *ke = static_cast<QKeyEvent *>(e);
        if (ke->key() == Qt::Key_Up || ke->key() == Qt::Key_Down) {
            if (m_history.isEmpty())
                return true;
            if (m_historyPos < 0)
                m_historyPos = int(m_history.size());
            m_historyPos = qBound(0, m_historyPos + (ke->key() == Qt::Key_Up ? -1 : 1), int(m_history.size()));
            m_input->setText(m_historyPos < m_history.size() ? m_history.at(m_historyPos) : QString());
            return true;
        }
        if (ke->key() == Qt::Key_C && ke->modifiers() & Qt::ControlModifier && !m_input->hasSelectedText()) {
            if (m_shell)
                ::kill(-pid_t(m_shell->processId()), SIGINT);
            appendOutput(QStringLiteral("^C\n"));
            return true;
        }
        if (ke->key() == Qt::Key_L && ke->modifiers() & Qt::ControlModifier) {
            m_output->clear();
            return true;
        }
    }
    return QWidget::eventFilter(o, e);
}
