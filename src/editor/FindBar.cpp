#include "FindBar.h"
#include "CodeEditor.h"

#include "core/IconProvider.h"

#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QRegularExpression>
#include <QTextBlock>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

QToolButton *tb(const QString &icon, const QString &tip, QWidget *parent, bool checkable = false)
{
    auto *b = new QToolButton(parent);
    IconProvider::bind(b, icon);
    b->setToolTip(tip);
    b->setCheckable(checkable);
    b->setAutoRaise(true);
    b->setIconSize(QSize(16, 16));
    return b;
}

} // namespace

FindBar::FindBar(CodeEditor *editor, QWidget *parent)
    : QFrame(parent)
    , m_editor(editor)
{
    setObjectName(QStringLiteral("FindBar"));
    setAutoFillBackground(true);
    auto *outer = new QHBoxLayout(this);
    outer->setContentsMargins(2, 3, 4, 3);
    outer->setSpacing(2);

    m_toggle = tb(QStringLiteral("expand"), tr("Toggle to switch between find and replace modes"), this);
    outer->addWidget(m_toggle, 0, Qt::AlignTop);

    auto *rows = new QVBoxLayout;
    rows->setSpacing(3);
    outer->addLayout(rows);

    auto *findRow = new QHBoxLayout;
    findRow->setSpacing(2);
    m_find = new QLineEdit(this);
    m_find->setPlaceholderText(tr("Search"));
    m_find->setClearButtonEnabled(true);
    findRow->addWidget(m_find);
    m_case = tb(QStringLiteral("match-case"), tr("Match case (Alt+C)"), this, true);
    m_word = tb(QStringLiteral("whole-word"), tr("Match whole word (Alt+W)"), this, true);
    m_regex = tb(QStringLiteral("regex"), tr("Use regular expressions (Alt+E)"), this, true);
    findRow->addWidget(m_case);
    findRow->addWidget(m_word);
    findRow->addWidget(m_regex);
    auto *prev = tb(QStringLiteral("arrow-up"), tr("Find previous (Shift+F3)"), this);
    auto *next = tb(QStringLiteral("arrow-down"), tr("Find next (F3)"), this);
    findRow->addWidget(prev);
    findRow->addWidget(next);
    m_count = new QLabel(this);
    m_count->setObjectName(QStringLiteral("FindBarCount"));
    m_count->setMinimumWidth(70);
    findRow->addWidget(m_count);
    auto *close = tb(QStringLiteral("close"), tr("Close (Esc)"), this);
    findRow->addWidget(close);
    rows->addLayout(findRow);

    m_replaceRow = new QWidget(this);
    auto *repRow = new QHBoxLayout(m_replaceRow);
    repRow->setContentsMargins(0, 0, 0, 0);
    repRow->setSpacing(2);
    m_replace = new QLineEdit(m_replaceRow);
    m_replace->setPlaceholderText(tr("Replace"));
    repRow->addWidget(m_replace);
    auto *repOne = tb(QStringLiteral("replace"), tr("Replace next (Alt+R)"), m_replaceRow);
    auto *repAll = tb(QStringLiteral("replace-all"), tr("Replace all (Alt+A)"), m_replaceRow);
    repRow->addWidget(repOne);
    repRow->addWidget(repAll);
    repRow->addStretch();
    rows->addWidget(m_replaceRow);
    m_replaceRow->hide();

    connect(m_toggle, &QToolButton::clicked, this, [this] { open(!m_replaceRow->isVisible()); });
    connect(m_find, &QLineEdit::textChanged, this, [this] { updateHighlights(); });
    connect(m_find, &QLineEdit::returnPressed, this, [this] { findNext(false); });
    connect(m_replace, &QLineEdit::returnPressed, this, &FindBar::replaceOne);
    for (QToolButton *b : {m_case, m_word, m_regex})
        connect(b, &QToolButton::toggled, this, &FindBar::updateHighlights);
    connect(prev, &QToolButton::clicked, this, [this] { findNext(true); });
    connect(next, &QToolButton::clicked, this, [this] { findNext(false); });
    connect(close, &QToolButton::clicked, this, [this] {
        hide();
        m_editor->setFindHighlights(QString(), {}, false);
        m_editor->setFocus();
    });
    connect(repOne, &QToolButton::clicked, this, &FindBar::replaceOne);
    connect(repAll, &QToolButton::clicked, this, &FindBar::replaceAll);
    hide();
}

void FindBar::open(bool replace)
{
    m_replaceRow->setVisible(replace);
    IconProvider::bind(m_toggle, replace ? QStringLiteral("collapse") : QStringLiteral("expand"));
    const QString sel = m_editor->textCursor().selectedText();
    if (!sel.isEmpty() && !sel.contains(QChar::ParagraphSeparator))
        m_find->setText(sel);
    else if (sel.isEmpty() && m_find->text().isEmpty())
        m_find->setText(m_editor->wordUnderCursor());
    adjustSize();
    reposition();
    show();
    raise();
    m_find->setFocus();
    m_find->selectAll();
    updateHighlights();
}

void FindBar::reposition()
{
    if (!parentWidget())
        return;
    adjustSize();
    const int sbw = 16;
    move(parentWidget()->width() - width() - sbw - 4, m_editor->geometry().top());
}

QTextDocument::FindFlags FindBar::flags() const
{
    QTextDocument::FindFlags f;
    if (m_case->isChecked())
        f |= QTextDocument::FindCaseSensitively;
    if (m_word->isChecked())
        f |= QTextDocument::FindWholeWords;
    return f;
}

void FindBar::updateHighlights()
{
    const QString text = m_find->text();
    m_editor->setFindHighlights(text, flags(), m_regex->isChecked());
    if (text.isEmpty()) {
        m_count->clear();
        return;
    }
    // Count matches and the index of the current one.
    int total = 0, current = 0;
    QTextCursor c(m_editor->document());
    const int caret = m_editor->textCursor().selectionStart();
    const QRegularExpression re(m_regex->isChecked() ? text : QRegularExpression::escape(text),
                                m_case->isChecked() ? QRegularExpression::NoPatternOption
                                                    : QRegularExpression::CaseInsensitiveOption);
    if (!re.isValid()) {
        m_count->setText(tr("Invalid regex"));
        return;
    }
    while (total < 10000) {
        c = m_regex->isChecked() || !m_word->isChecked() ? m_editor->document()->find(re, c, flags())
                                                          : m_editor->document()->find(text, c, flags());
        if (c.isNull() || !c.hasSelection())
            break;
        ++total;
        if (c.selectionStart() <= caret)
            current = total;
    }
    m_count->setText(total == 0 ? tr("No results") : tr("%1 of %2").arg(qMax(1, current)).arg(total));
}

void FindBar::findNext(bool backwards)
{
    const QString text = m_find->text();
    if (text.isEmpty())
        return;
    QTextDocument::FindFlags f = flags();
    if (backwards)
        f |= QTextDocument::FindBackward;
    QTextDocument *doc = m_editor->document();
    QTextCursor from = m_editor->textCursor();
    auto doFind = [&](const QTextCursor &start) {
        if (m_regex->isChecked())
            return doc->find(QRegularExpression(text, m_case->isChecked() ? QRegularExpression::NoPatternOption
                                                                           : QRegularExpression::CaseInsensitiveOption),
                             start, f);
        return doc->find(text, start, f);
    };
    QTextCursor found = doFind(from);
    if (found.isNull()) { // wrap around
        QTextCursor wrap(doc);
        if (backwards)
            wrap.movePosition(QTextCursor::End);
        found = doFind(wrap);
    }
    if (!found.isNull()) {
        m_editor->setTextCursor(found);
        m_editor->centerCursor();
    }
    updateHighlights();
}

void FindBar::replaceOne()
{
    QTextCursor c = m_editor->textCursor();
    const QString sel = c.selectedText();
    const bool matches = m_regex->isChecked()
                             ? QRegularExpression(QStringLiteral("^(?:") + m_find->text() + QStringLiteral(")$")).match(sel).hasMatch()
                             : sel.compare(m_find->text(), m_case->isChecked() ? Qt::CaseSensitive : Qt::CaseInsensitive) == 0;
    if (c.hasSelection() && matches) {
        QString rep = m_replace->text();
        if (m_regex->isChecked()) {
            QString s = sel;
            s.replace(QRegularExpression(m_find->text()), rep);
            rep = s;
        }
        c.insertText(rep);
    }
    findNext(false);
}

void FindBar::replaceAll()
{
    const QString text = m_find->text();
    if (text.isEmpty())
        return;
    QTextDocument *doc = m_editor->document();
    QTextCursor edit(doc);
    edit.beginEditBlock();
    QTextCursor c(doc);
    int n = 0;
    const QRegularExpression re(m_regex->isChecked() ? text : QRegularExpression::escape(text),
                                m_case->isChecked() ? QRegularExpression::NoPatternOption
                                                    : QRegularExpression::CaseInsensitiveOption);
    while (n < 100000) {
        c = m_regex->isChecked() || !m_word->isChecked() ? doc->find(re, c, flags()) : doc->find(text, c, flags());
        if (c.isNull() || !c.hasSelection())
            break;
        QString rep = m_replace->text();
        if (m_regex->isChecked()) {
            QString s = c.selectedText();
            s.replace(re, rep);
            rep = s;
        }
        c.insertText(rep);
        ++n;
    }
    edit.endEditBlock();
    m_count->setText(tr("%1 replaced").arg(n));
    m_editor->setFindHighlights(text, flags(), m_regex->isChecked());
}

void FindBar::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Escape) {
        hide();
        m_editor->setFindHighlights(QString(), {}, false);
        m_editor->setFocus();
        return;
    }
    if (e->key() == Qt::Key_F3) {
        findNext(e->modifiers() & Qt::ShiftModifier);
        return;
    }
    if (e->modifiers() & Qt::AltModifier) {
        switch (e->key()) {
        case Qt::Key_C: m_case->toggle(); return;
        case Qt::Key_W: m_word->toggle(); return;
        case Qt::Key_E: m_regex->toggle(); return;
        case Qt::Key_R: replaceOne(); return;
        case Qt::Key_A: replaceAll(); return;
        default: break;
        }
    }
    QFrame::keyPressEvent(e);
}
