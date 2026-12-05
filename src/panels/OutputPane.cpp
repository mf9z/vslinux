#include "OutputPane.h"
#include "ToolWindowHeader.h"

#include "build/DiagnosticParser.h"
#include "core/IconProvider.h"
#include "core/Settings.h"
#include "core/ThemeManager.h"

#include <QComboBox>
#include <QLabel>
#include <QMouseEvent>
#include <QPlainTextDocumentLayout>
#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QScrollBar>
#include <QTextBlock>
#include <QToolBar>
#include <QVBoxLayout>

OutputPane::OutputPane(QWidget *parent)
    : QWidget(parent)
{
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);
    QToolBar *tb = ToolWindowHeader::makePaneToolbar(this);
    tb->addWidget(new QLabel(tr(" Show output from: "), tb));
    m_source = new QComboBox(tb);
    m_source->setMinimumWidth(220);
    tb->addWidget(m_source);
    tb->addSeparator();
    QAction *clear = tb->addAction(tr("Clear All"));
    IconProvider::bind(clear, QStringLiteral("clean"));
    QAction *wrap = tb->addAction(tr("Toggle Word Wrap"));
    IconProvider::bind(wrap, QStringLiteral("format"));
    wrap->setCheckable(true);
    v->addWidget(tb);

    m_view = new QPlainTextEdit(this);
    m_view->setReadOnly(true);
    m_view->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_view->setFrameShape(QFrame::NoFrame);
    m_view->setUndoRedoEnabled(false);
    m_view->viewport()->installEventFilter(this);
    v->addWidget(m_view, 1);

    auto applyFont = [this] {
        QFont f(Settings::defaultMonospaceFont());
        f.setPointSize(qMax(8, Settings::integer(QStringLiteral("editor/fontSize")) - 1));
        m_view->setFont(f);
        const auto &tm = ThemeManager::instance();
        m_view->setStyleSheet(QStringLiteral("QPlainTextEdit { background: %1; color: %2; }")
                                  .arg(tm.color(QStringLiteral("editor.background")).name(),
                                       tm.color(QStringLiteral("editor.text")).name()));
    };
    applyFont();
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, applyFont);

    connect(m_source, &QComboBox::currentTextChanged, this, [this](const QString &s) {
        if (!s.isEmpty())
            m_view->setDocument(document(s));
    });
    connect(clear, &QAction::triggered, this, [this] { this->clear(m_source->currentText()); });
    connect(wrap, &QAction::toggled, this, [this](bool on) {
        m_view->setLineWrapMode(on ? QPlainTextEdit::WidgetWidth : QPlainTextEdit::NoWrap);
    });

    m_flushTimer.setSingleShot(true);
    m_flushTimer.setInterval(40);
    connect(&m_flushTimer, &QTimer::timeout, this, &OutputPane::flush);

    document(tr("Build"));
    document(tr("Debug"));
    document(tr("General"));
}

QTextDocument *OutputPane::document(const QString &source)
{
    auto it = m_docs.find(source);
    if (it != m_docs.end())
        return it.value();
    auto *doc = new QTextDocument(this);
    doc->setDocumentLayout(new QPlainTextDocumentLayout(doc));
    doc->setMaximumBlockCount(50000);
    doc->setUndoRedoEnabled(false);
    doc->setDefaultFont(m_view->font());
    m_docs.insert(source, doc);
    m_source->addItem(source);
    if (m_source->count() == 1)
        m_view->setDocument(doc);
    return doc;
}

void OutputPane::append(const QString &source, const QString &text, bool newline)
{
    document(source);
    QString &buf = m_pending[source];
    buf += text;
    if (newline)
        buf += u'\n';
    if (!m_flushTimer.isActive())
        m_flushTimer.start();
}

void OutputPane::flush()
{
    for (auto it = m_pending.begin(); it != m_pending.end(); ++it) {
        if (it.value().isEmpty())
            continue;
        QTextDocument *doc = document(it.key());
        const bool visible = m_view->document() == doc;
        QScrollBar *sb = m_view->verticalScrollBar();
        const bool atBottom = !visible || sb->value() >= sb->maximum() - 4;
        QTextCursor c(doc);
        c.movePosition(QTextCursor::End);
        QString text = it.value();
        if (text.endsWith(u'\n'))
            text.chop(1);
        if (!doc->isEmpty())
            c.insertBlock();
        c.insertText(text);
        it.value().clear();
        if (visible && atBottom)
            sb->setValue(sb->maximum());
    }
}

void OutputPane::clear(const QString &source)
{
    m_pending.remove(source);
    if (QTextDocument *d = m_docs.value(source))
        d->clear();
}

void OutputPane::show(const QString &source)
{
    document(source);
    m_source->setCurrentText(source);
}

bool OutputPane::eventFilter(QObject *o, QEvent *e)
{
    if (o == m_view->viewport() && e->type() == QEvent::MouseButtonDblClick) {
        auto *me = static_cast<QMouseEvent *>(e);
        const QTextCursor c = m_view->cursorForPosition(me->position().toPoint());
        QString line = c.block().text();
        static const QRegularExpression prefix(QStringLiteral("^\\d+>"));
        line.remove(prefix);
        if (auto d = DiagnosticParser::parseLine(line); d && !d->file.isEmpty() && d->line > 0) {
            emit navigateRequested(d->file, d->line, d->column);
            return true;
        }
    }
    return QWidget::eventFilter(o, e);
}
