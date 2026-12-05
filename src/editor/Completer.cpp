#include "Completer.h"
#include "CppLexer.h"

#include "core/IconProvider.h"
#include "core/ThemeManager.h"

#include <QKeyEvent>
#include <QPlainTextEdit>
#include <QScrollBar>

#include <algorithm>

namespace {

QString iconFor(Completer::Kind k)
{
    switch (k) {
    case Completer::Kind::Keyword: return QStringLiteral("keyword");
    case Completer::Kind::Function: return QStringLiteral("function");
    case Completer::Kind::Type: return QStringLiteral("class");
    case Completer::Kind::Macro: return QStringLiteral("macro");
    case Completer::Kind::Snippet: return QStringLiteral("snippet");
    case Completer::Kind::Variable: break;
    }
    return QStringLiteral("variable");
}

} // namespace

Completer::Completer(QPlainTextEdit *editor)
    : QListWidget(editor->window())
    , m_editor(editor)
{
    setWindowFlags(Qt::ToolTip | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setFocusPolicy(Qt::NoFocus);
    setUniformItemSizes(true); // fast layout for long lists
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setIconSize(QSize(16, 16));
    hide();
    connect(this, &QListWidget::itemClicked, this, [this] { accept(); });
    auto restyle = [this] {
        const auto &tm = ThemeManager::instance();
        setStyleSheet(QStringLiteral("QListWidget { background: %1; color: %2; border: 1px solid %3; }"
                                     "QListWidget::item { padding: 1px 4px; }"
                                     "QListWidget::item:selected { background: %4; color: %2; }")
                          .arg(tm.color(QStringLiteral("editor.completion")).name(),
                               tm.color(QStringLiteral("text")).name(),
                               tm.color(QStringLiteral("border")).name(),
                               tm.color(QStringLiteral("editor.completionSelected")).name()));
    };
    restyle();
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, restyle);
}

void Completer::indexDocument(const QString &text)
{
    m_docWords.clear();
    const qsizetype n = text.size();
    qsizetype i = 0;
    const QChar *d = text.constData();
    while (i < n) {
        if (d[i].isLetter() || d[i] == u'_') {
            const qsizetype s = i;
            while (i < n && (d[i].isLetterOrNumber() || d[i] == u'_'))
                ++i;
            if (i - s < 3 || i - s > 64)
                continue;
            const QString w(d + s, i - s);
            if (CppLexer::isKeyword(w) || CppLexer::isControlKeyword(w))
                continue;
            qsizetype k = i;
            while (k < n && d[k] == u' ')
                ++k;
            Kind kind = Kind::Variable;
            if (k < n && d[k] == u'(')
                kind = Kind::Function;
            else if (w.at(0).isUpper() && w != w.toUpper())
                kind = Kind::Type;
            else if (w == w.toUpper())
                kind = Kind::Macro;
            auto it = m_docWords.find(w);
            if (it == m_docWords.end())
                m_docWords.insert(w, kind);
            else if (kind == Kind::Function)
                *it = kind;
            continue;
        }
        if (d[i] == u'"') { // skip string contents
            ++i;
            while (i < n && d[i] != u'"' && d[i] != u'\n') {
                if (d[i] == u'\\')
                    ++i;
                ++i;
            }
        }
        ++i;
    }
}

bool Completer::showFor(const QString &prefix, const QRect &cursorRect, bool explicitInvoke)
{
    m_prefix = prefix;
    QVector<Entry> entries;
    entries.reserve(64);
    auto consider = [&](const QString &w, Kind k) {
        if (w.startsWith(prefix, Qt::CaseInsensitive) && w != prefix)
            entries.append({w, k});
    };
    for (const QString &k : CppLexer::keywords())
        consider(k, Kind::Keyword);
    for (const QString &k : CppLexer::standardIdentifiers())
        if (!m_docWords.contains(k))
            consider(k, CppLexer::isKnownType(k) ? Kind::Type : Kind::Function);
    for (auto it = m_docWords.cbegin(); it != m_docWords.cend(); ++it)
        consider(it.key(), it.value());

    if (entries.isEmpty()) {
        hide();
        return false;
    }
    // Case-sensitive prefix matches first, then alphabetical (like VS).
    std::sort(entries.begin(), entries.end(), [&](const Entry &a, const Entry &b) {
        const bool as = a.word.startsWith(prefix), bs = b.word.startsWith(prefix);
        if (as != bs)
            return as;
        return a.word.compare(b.word, Qt::CaseInsensitive) < 0;
    });
    if (entries.size() > 200)
        entries.resize(200);

    clear();
    for (const Entry &e : std::as_const(entries)) {
        auto *item = new QListWidgetItem(IconProvider::icon(iconFor(e.kind)), e.word);
        addItem(item);
    }
    setCurrentRow(0);

    const int rowH = sizeHintForRow(0) > 0 ? sizeHintForRow(0) : 18;
    const int rows = qMin(count(), 10);
    int width = 0;
    const QFontMetrics fm(font());
    for (int i = 0; i < qMin(count(), 50); ++i)
        width = qMax(width, fm.horizontalAdvance(item(i)->text()));
    resize(qBound(180, width + 60, 480), rows * rowH + 4);
    QPoint pos = m_editor->viewport()->mapToGlobal(cursorRect.bottomLeft() + QPoint(0, 2));
    move(pos);
    show();
    raise();
    Q_UNUSED(explicitInvoke)
    return true;
}

bool Completer::handleKey(QKeyEvent *e)
{
    if (!isVisible())
        return false;
    switch (e->key()) {
    case Qt::Key_Up:
        setCurrentRow(qMax(0, currentRow() - 1));
        return true;
    case Qt::Key_Down:
        setCurrentRow(qMin(count() - 1, currentRow() + 1));
        return true;
    case Qt::Key_PageUp:
        setCurrentRow(qMax(0, currentRow() - 9));
        return true;
    case Qt::Key_PageDown:
        setCurrentRow(qMin(count() - 1, currentRow() + 9));
        return true;
    case Qt::Key_Return:
    case Qt::Key_Enter:
    case Qt::Key_Tab:
        accept();
        return true;
    case Qt::Key_Escape:
        hide();
        return true;
    default:
        return false;
    }
}

void Completer::accept()
{
    if (QListWidgetItem *it = currentItem())
        emit accepted(it->text(), m_prefix);
    hide();
}
