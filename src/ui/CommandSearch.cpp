#include "CommandSearch.h"

#include "core/IconProvider.h"

#include <QAction>
#include <QCoreApplication>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

namespace {

// Subsequence score: higher is better, -1 = no match. Rewards contiguous runs
// and matches at word starts, like most "command palette" matchers.
int fuzzyScore(const QString &needle, const QString &hay)
{
    if (needle.isEmpty())
        return 0;
    int score = 0, run = 0, hi = 0;
    for (QChar n : needle) {
        n = n.toLower();
        bool found = false;
        while (hi < hay.size()) {
            const QChar h = hay.at(hi).toLower();
            const bool wordStart = hi == 0 || !hay.at(hi - 1).isLetterOrNumber();
            ++hi;
            if (h == n) {
                run++;
                score += 1 + run * 2 + (wordStart ? 6 : 0);
                found = true;
                break;
            }
            run = 0;
        }
        if (!found)
            return -1;
    }
    if (hay.contains(needle, Qt::CaseInsensitive))
        score += 40;
    return score - hay.size() / 8;
}

QString stripMnemonic(QString s)
{
    s.remove(u'&');
    return s;
}

} // namespace

CommandSearch::CommandSearch(QMenuBar *menus, QWidget *parent)
    : QFrame(parent, Qt::Popup)
    , m_menus(menus)
{
    setObjectName(QStringLiteral("CommandSearch"));
    setFrameShape(QFrame::StyledPanel);
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(6, 6, 6, 6);
    v->setSpacing(4);
    m_input = new QLineEdit(this);
    m_input->setPlaceholderText(tr("Search for features and commands"));
    m_input->addAction(IconProvider::icon(QStringLiteral("search")), QLineEdit::LeadingPosition);
    m_input->installEventFilter(this);
    v->addWidget(m_input);
    auto *hint = new QLabel(tr("Feature search"), this);
    hint->setObjectName(QStringLiteral("MutedLabel"));
    v->addWidget(hint);
    m_list = new QListWidget(this);
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setUniformItemSizes(true);
    m_list->setIconSize(QSize(16, 16));
    v->addWidget(m_list, 1);
    connect(m_input, &QLineEdit::textChanged, this, &CommandSearch::filter);
    connect(m_list, &QListWidget::itemActivated, this, &CommandSearch::triggerCurrent);
    connect(m_list, &QListWidget::itemClicked, this, &CommandSearch::triggerCurrent);
}

void CommandSearch::collect()
{
    m_entries.clear();
    std::function<void(QMenu *, const QString &)> walk = [&](QMenu *menu, const QString &path) {
        for (QAction *a : menu->actions()) {
            if (a->isSeparator() || a->text().isEmpty())
                continue;
            const QString text = stripMnemonic(a->text());
            if (a->menu()) {
                walk(a->menu(), path + text + QStringLiteral(" > "));
                continue;
            }
            m_entries.push_back({a, path, text});
        }
    };
    for (QAction *top : m_menus->actions())
        if (top->menu())
            walk(top->menu(), stripMnemonic(top->text()) + QStringLiteral(" > "));
}

void CommandSearch::popup(const QPoint &globalTopLeft, int width)
{
    // Menus may be rebuilt (recent files etc.), so collect each time; it is a
    // few hundred actions and takes well under a millisecond.
    collect();
    m_input->clear();
    filter({});
    resize(qMax(width, 420), 420);
    move(globalTopLeft);
    show();
    m_input->setFocus();
}

void CommandSearch::filter(const QString &text)
{
    m_list->clear();
    struct Scored
    {
        int score;
        const Entry *e;
    };
    QVector<Scored> hits;
    hits.reserve(m_entries.size());
    for (const Entry &e : m_entries) {
        if (!e.action)
            continue;
        const int s = text.isEmpty() ? 0 : qMax(fuzzyScore(text, e.text) * 2, fuzzyScore(text, e.path + e.text));
        if (s >= 0)
            hits.push_back({s, &e});
    }
    std::stable_sort(hits.begin(), hits.end(), [](const Scored &a, const Scored &b) { return a.score > b.score; });
    const int limit = text.isEmpty() ? 40 : 60;
    for (int i = 0; i < hits.size() && i < limit; ++i) {
        const Entry &e = *hits[i].e;
        QString label = e.text;
        const QString sc = e.action->shortcut().toString(QKeySequence::NativeText);
        if (!sc.isEmpty())
            label += QStringLiteral("    (") + sc + u')';
        auto *it = new QListWidgetItem(e.action->icon(), label + QStringLiteral("\n    ") + e.path.chopped(3), m_list);
        it->setData(Qt::UserRole, QVariant::fromValue(static_cast<QObject *>(e.action.data())));
        if (!e.action->isEnabled())
            it->setForeground(palette().color(QPalette::Disabled, QPalette::Text));
    }
    if (m_list->count())
        m_list->setCurrentRow(0);
}

void CommandSearch::triggerCurrent()
{
    QListWidgetItem *it = m_list->currentItem();
    if (!it)
        return;
    auto *a = qobject_cast<QAction *>(it->data(Qt::UserRole).value<QObject *>());
    hide();
    if (a && a->isEnabled())
        QTimer::singleShot(0, a, &QAction::trigger);
}

bool CommandSearch::eventFilter(QObject *o, QEvent *e)
{
    if (o == m_input && e->type() == QEvent::KeyPress) {
        auto *ke = static_cast<QKeyEvent *>(e);
        switch (ke->key()) {
        case Qt::Key_Down:
        case Qt::Key_Up:
        case Qt::Key_PageDown:
        case Qt::Key_PageUp:
            QCoreApplication::sendEvent(m_list, e);
            return true;
        case Qt::Key_Return:
        case Qt::Key_Enter:
            triggerCurrent();
            return true;
        case Qt::Key_Escape:
            hide();
            return true;
        default:
            break;
        }
    }
    return QFrame::eventFilter(o, e);
}
