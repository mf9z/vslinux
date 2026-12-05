#include "DebugPanes.h"
#include "ToolWindowHeader.h"

#include "core/IconProvider.h"
#include "core/ThemeManager.h"
#include "debug/BreakpointStore.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QShortcut>
#include <QStyledItemDelegate>
#include <QToolBar>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

// Thin vertical separators between columns, as in VS's debugger grids.
class GridDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter *p, const QStyleOptionViewItem &opt, const QModelIndex &idx) const override
    {
        QStyledItemDelegate::paint(p, opt, idx);
        p->save();
        p->setPen(ThemeManager::instance().color(QStringLiteral("border")));
        p->drawLine(opt.rect.topRight(), opt.rect.bottomRight());
        p->restore();
    }
};

QTreeWidget *makeTree(QWidget *parent, const QStringList &headers)
{
    auto *t = new QTreeWidget(parent);
    t->setItemDelegate(new GridDelegate(t));
    t->setColumnCount(int(headers.size()));
    t->setHeaderLabels(headers);
    t->setUniformRowHeights(true);
    t->setIndentation(14);
    t->header()->setStretchLastSection(true);
    t->setAlternatingRowColors(false);
    return t;
}

QVBoxLayout *paneLayout(QWidget *w)
{
    auto *v = new QVBoxLayout(w);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);
    return v;
}

// Splits "a = 1, b = {c = 2}, d = 0x1" at top-level commas.
QStringList splitTopLevel(QStringView s)
{
    QStringList parts;
    int depth = 0;
    bool inStr = false;
    qsizetype start = 0;
    for (qsizetype i = 0; i < s.size(); ++i) {
        const QChar c = s.at(i);
        if (c == u'"' && (i == 0 || s.at(i - 1) != u'\\'))
            inStr = !inStr;
        if (inStr)
            continue;
        if (c == u'{' || c == u'[' || c == u'(' || c == u'<')
            ++depth;
        else if (c == u'}' || c == u']' || c == u')' || c == u'>')
            --depth;
        else if (c == u',' && depth == 0) {
            parts << s.mid(start, i - start).trimmed().toString();
            start = i + 1;
        }
    }
    const QString last = s.mid(start).trimmed().toString();
    if (!last.isEmpty())
        parts << last;
    return parts;
}

// Shows items whose text matches, plus their ancestors, down to `depth` levels.
bool filterItem(QTreeWidgetItem *it, const QString &needle, int depth)
{
    bool match = needle.isEmpty();
    for (int c = 0; !match && c < it->columnCount(); ++c)
        match = it->text(c).contains(needle, Qt::CaseInsensitive);
    bool childMatch = false;
    for (int i = 0; i < it->childCount(); ++i)
        childMatch |= (depth > 1 || needle.isEmpty()) ? filterItem(it->child(i), needle, depth - 1) : false;
    it->setHidden(!match && !childMatch);
    if (childMatch && !needle.isEmpty())
        it->setExpanded(true);
    return match || childMatch;
}

} // namespace

// ------------------------------------------------------------------ Search row

QLineEdit *LocalsPane::addSearchRow(QWidget *pane, QTreeWidget *tree, bool withDepth)
{
    auto *row = new QWidget(pane);
    row->setObjectName(QStringLiteral("PaneToolbar"));
    row->setAttribute(Qt::WA_StyledBackground);
    auto *h = new QHBoxLayout(row);
    h->setContentsMargins(4, 3, 4, 3);
    h->setSpacing(4);
    auto *search = new QLineEdit(row);
    search->setPlaceholderText(tr("Search (Ctrl+E)"));
    search->setClearButtonEnabled(true);
    search->setMaximumWidth(220);
    search->addAction(IconProvider::icon(QStringLiteral("search")), QLineEdit::TrailingPosition);
    h->addWidget(search);
    auto *sc = new QShortcut(QKeySequence(tr("Ctrl+E")), pane);
    sc->setContext(Qt::WidgetWithChildrenShortcut);
    QObject::connect(sc, &QShortcut::activated, search, [search] { search->setFocus(); search->selectAll(); });
    for (bool back : {true, false}) {
        auto *b = new QToolButton(row);
        IconProvider::bind(b, back ? QStringLiteral("back") : QStringLiteral("forward"));
        b->setAutoRaise(true);
        b->setEnabled(false);
        b->setToolTip(back ? tr("Search Previous") : tr("Search Next"));
        h->addWidget(b);
    }
    QComboBox *depth = nullptr;
    if (withDepth) {
        h->addWidget(new QLabel(tr("Search Depth:"), row));
        depth = new QComboBox(row);
        for (int i = 1; i <= 10; ++i)
            depth->addItem(QString::number(i), i);
        depth->setCurrentIndex(2);
        h->addWidget(depth);
    }
    h->addStretch(1);
    auto apply = [tree, search, depth] {
        const int d = depth ? depth->currentData().toInt() : 1;
        for (int i = 0; i < tree->topLevelItemCount(); ++i)
            filterItem(tree->topLevelItem(i), search->text().trimmed(), d);
    };
    QObject::connect(search, &QLineEdit::textChanged, tree, apply);
    if (depth)
        QObject::connect(depth, &QComboBox::currentIndexChanged, tree, apply);
    // Re-apply after the tree is repopulated.
    QObject::connect(tree->model(), &QAbstractItemModel::modelReset, tree, apply);
    QObject::connect(tree->model(), &QAbstractItemModel::rowsInserted, tree, [tree, search, apply](const QModelIndex &parent) {
        if (!parent.isValid() && !search->text().isEmpty())
            apply();
    });
    static_cast<QVBoxLayout *>(pane->layout())->addWidget(row);
    return search;
}

// ------------------------------------------------------------------ Locals

LocalsPane::LocalsPane(bool autos, QWidget *parent)
    : QWidget(parent)
    , m_autos(autos)
{
    auto *v = paneLayout(this);
    m_tree = makeTree(this, {tr("Name"), tr("Value"), tr("Type")});
    m_tree->setColumnWidth(0, 160);
    m_tree->setColumnWidth(1, 260);
    LocalsPane::addSearchRow(this, m_tree, true);
    v->addWidget(m_tree);
}

void LocalsPane::setAutoNames(const QSet<QString> &names)
{
    if (names == m_autoNames)
        return;
    m_autoNames = names;
    if (m_autos)
        rebuild();
}

void LocalsPane::addValueChildren(QTreeWidgetItem *item, const QString &value)
{
    const QString v = value.trimmed();
    if (!v.startsWith(u'{') || !v.endsWith(u'}'))
        return;
    const QStringList parts = splitTopLevel(QStringView(v).mid(1, v.size() - 2));
    int index = 0;
    for (const QString &p : parts) {
        auto *child = new QTreeWidgetItem(item);
        const qsizetype eq = p.indexOf(QStringLiteral(" = "));
        if (eq > 0 && !p.left(eq).contains(u'{') && !p.left(eq).contains(u'"')) {
            child->setText(0, p.left(eq));
            child->setText(1, p.mid(eq + 3));
        } else {
            child->setText(0, QStringLiteral("[%1]").arg(index));
            child->setText(1, p);
        }
        child->setIcon(0, IconProvider::icon(QStringLiteral("variable")));
        addValueChildren(child, child->text(1));
        ++index;
        if (index > 500)
            break;
    }
}

void LocalsPane::setVariables(const QVector<Variable> &vars)
{
    QHash<QString, QString> now;
    m_changed.clear();
    for (const Variable &var : vars) {
        if (m_previous.contains(var.name) && m_previous.value(var.name) != var.value)
            m_changed.insert(var.name, var.value);
        now.insert(var.name, var.value);
    }
    m_previous = now;
    m_vars = vars;
    rebuild();
}

void LocalsPane::rebuild()
{
    QSet<QString> expanded;
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i)
        if (m_tree->topLevelItem(i)->isExpanded())
            expanded.insert(m_tree->topLevelItem(i)->text(0));
    m_tree->setUpdatesEnabled(false);
    m_tree->clear();
    const QColor changed = ThemeManager::instance().color(QStringLiteral("editor.errorSquiggle"));
    for (const Variable &var : std::as_const(m_vars)) {
        // Compiler-generated range-for temporaries; VS doesn't show these.
        if (var.name.startsWith(QStringLiteral("__for_")))
            continue;
        if (m_autos && !m_autoNames.contains(var.name))
            continue;
        auto *it = new QTreeWidgetItem(m_tree);
        it->setText(0, var.name);
        it->setText(1, var.value);
        it->setText(2, var.type);
        it->setToolTip(1, var.value);
        it->setIcon(0, IconProvider::icon(QStringLiteral("variable")));
        if (m_changed.contains(var.name))
            it->setForeground(1, changed);
        addValueChildren(it, var.value);
        if (expanded.contains(var.name))
            it->setExpanded(true);
    }
    m_tree->setUpdatesEnabled(true);
}

// ------------------------------------------------------------------ Watch

WatchPane::WatchPane(Debugger *debugger, QWidget *parent)
    : QWidget(parent)
    , m_debugger(debugger)
{
    auto *v = paneLayout(this);
    m_tree = makeTree(this, {tr("Name"), tr("Value"), tr("Type")});
    m_tree->setColumnWidth(0, 160);
    m_tree->setColumnWidth(1, 260);
    m_tree->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed
                            | QAbstractItemView::SelectedClicked);
    LocalsPane::addSearchRow(this, m_tree, true);
    v->addWidget(m_tree);
    connect(m_tree, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *, int col) {
        if (col == 0) {
            ensureEmptyRow();
            refresh();
        }
    });
    connect(m_debugger, &Debugger::refreshWatches, this, &WatchPane::refresh);
    ensureEmptyRow();
}

void WatchPane::ensureEmptyRow()
{
    const QSignalBlocker block(m_tree);
    // Remove blank rows except the trailing "add item" row.
    for (int i = m_tree->topLevelItemCount() - 2; i >= 0; --i)
        if (m_tree->topLevelItem(i)->text(0).trimmed().isEmpty())
            delete m_tree->takeTopLevelItem(i);
    const int n = m_tree->topLevelItemCount();
    if (n == 0 || !m_tree->topLevelItem(n - 1)->text(0).isEmpty()) {
        auto *it = new QTreeWidgetItem(m_tree);
        it->setFlags(it->flags() | Qt::ItemIsEditable);
        it->setToolTip(0, tr("Add item to watch"));
    }
}

void WatchPane::addExpression(const QString &expr)
{
    {
        const QSignalBlocker block(m_tree);
        QTreeWidgetItem *last = m_tree->topLevelItem(m_tree->topLevelItemCount() - 1);
        last->setText(0, expr);
    }
    ensureEmptyRow();
    refresh();
}

void WatchPane::refresh()
{
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
        QTreeWidgetItem *it = m_tree->topLevelItem(i);
        const QString expr = it->text(0).trimmed();
        if (expr.isEmpty())
            continue;
        QPointer<QTreeWidget> tree = m_tree;
        m_debugger->evaluate(expr, [tree, it, expr](bool ok, const QString &value) {
            if (!tree || tree->indexOfTopLevelItem(it) < 0)
                return;
            const QSignalBlocker block(tree);
            qDeleteAll(it->takeChildren());
            it->setText(1, ok ? value : (value.isEmpty() ? QObject::tr("(not available while running)") : value));
            it->setForeground(1, ok ? QBrush() : QBrush(ThemeManager::instance().color(QStringLiteral("editor.errorSquiggle"))));
            if (ok)
                LocalsPane::addValueChildren(it, value);
        });
    }
}

// ------------------------------------------------------------------ Call stack

CallStackPane::CallStackPane(QWidget *parent)
    : QWidget(parent)
{
    auto *v = paneLayout(this);
    m_tree = makeTree(this, {QString(), tr("Name"), tr("Language")});
    m_tree->setRootIsDecorated(false);
    m_tree->setColumnWidth(0, 22);
    m_tree->setColumnWidth(1, 420);
    QLineEdit *search = LocalsPane::addSearchRow(this, m_tree, false);
    // "Show External Code" sits on the search row, after the arrows.
    auto *row = search->parentWidget();
    m_external = new QCheckBox(tr("Show External Code"), row);
    m_external->setToolTip(tr("Show frames from code without source (system libraries)"));
    static_cast<QHBoxLayout *>(row->layout())->insertWidget(row->layout()->count() - 1, m_external);
    connect(m_external, &QCheckBox::toggled, this, &CallStackPane::rebuild);
    v->addWidget(m_tree);
    connect(m_tree, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *it) {
        const QVariant level = it->data(0, Qt::UserRole);
        if (level.isValid())
            emit frameActivated(level.toInt());
    });
}

void CallStackPane::setFrames(const QVector<StackFrame> &frames, int current, const QString &program)
{
    m_frames = frames;
    m_current = current;
    m_program = program;
    rebuild();
}

void CallStackPane::rebuild()
{
    m_tree->clear();
    const QString module = QFileInfo(m_program).fileName();
    const QColor dim = ThemeManager::instance().color(QStringLiteral("textDisabled"));
    const bool showExternal = m_external->isChecked();
    bool inExternal = false;
    for (const StackFrame &f : std::as_const(m_frames)) {
        const int current = m_current;
        // Like VS, consecutive frames without source collapse into one row.
        if (f.file.isEmpty() && !showExternal && f.level != current) {
            if (!inExternal) {
                auto *ext = new QTreeWidgetItem(m_tree);
                ext->setText(1, tr("[External Code]"));
                ext->setForeground(1, dim);
            }
            inExternal = true;
            continue;
        }
        inExternal = false;
        auto *it = new QTreeWidgetItem(m_tree);
        if (f.level == current)
            it->setIcon(0, IconProvider::icon(QStringLiteral("debug-arrow")));
        QString name = (f.module.isEmpty() ? module : QFileInfo(f.module).fileName()) + u'!' + f.function + QStringLiteral("()");
        if (f.line > 0)
            name += QStringLiteral(" Line %1").arg(f.line);
        else
            name += QStringLiteral(" ") + f.address;
        it->setText(1, name);
        it->setText(2, f.file.isEmpty() ? QString() : (f.file.endsWith(QStringLiteral(".c")) ? QStringLiteral("C") : QStringLiteral("C++")));
        if (f.file.isEmpty())
            it->setForeground(1, dim);
        it->setData(0, Qt::UserRole, f.level);
    }
}

// ------------------------------------------------------------------ Breakpoints

BreakpointsPane::BreakpointsPane(QWidget *parent)
    : QWidget(parent)
{
    auto *v = paneLayout(this);
    QToolBar *tb = ToolWindowHeader::makePaneToolbar(this);
    QAction *del = tb->addAction(tr("Delete"));
    IconProvider::bind(del, QStringLiteral("delete"));
    QAction *delAll = tb->addAction(tr("Delete All Breakpoints"));
    IconProvider::bind(delAll, QStringLiteral("breakpoints-window"));
    QAction *toggleAll = tb->addAction(tr("Enable or Disable All Breakpoints"));
    IconProvider::bind(toggleAll, QStringLiteral("breakpoint-disabled"));
    v->addWidget(tb);
    m_tree = makeTree(this, {tr("Name"), tr("Condition"), tr("Hit Count")});
    m_tree->setRootIsDecorated(false);
    m_tree->setColumnWidth(0, 320);
    v->addWidget(m_tree);

    connect(&BreakpointStore::instance(), &BreakpointStore::changed, this, &BreakpointsPane::refresh);
    connect(&BreakpointStore::instance(), &BreakpointStore::cleared, this, &BreakpointsPane::refresh);
    connect(m_tree, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *it) {
        if (m_updating)
            return;
        BreakpointStore::instance().setEnabled(it->data(0, Qt::UserRole).toString(), it->data(0, Qt::UserRole + 1).toInt(),
                                               it->checkState(0) == Qt::Checked);
    });
    connect(m_tree, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *it) {
        emit navigateRequested(it->data(0, Qt::UserRole).toString(), it->data(0, Qt::UserRole + 1).toInt(), 1);
    });
    connect(del, &QAction::triggered, this, [this] {
        if (QTreeWidgetItem *it = m_tree->currentItem())
            BreakpointStore::instance().remove(it->data(0, Qt::UserRole).toString(), it->data(0, Qt::UserRole + 1).toInt());
    });
    connect(delAll, &QAction::triggered, this, [] { BreakpointStore::instance().clear(); });
    connect(toggleAll, &QAction::triggered, this, [] {
        const auto all = BreakpointStore::instance().all();
        bool anyEnabled = false;
        for (const Breakpoint &b : all)
            anyEnabled |= b.enabled;
        for (const Breakpoint &b : all)
            BreakpointStore::instance().setEnabled(b.file, b.line, !anyEnabled);
    });
    refresh();
}

void BreakpointsPane::refresh()
{
    m_updating = true;
    m_tree->clear();
    for (const Breakpoint &b : BreakpointStore::instance().all()) {
        auto *it = new QTreeWidgetItem(m_tree);
        it->setText(0, QStringLiteral("%1, line %2").arg(QFileInfo(b.file).fileName()).arg(b.line));
        it->setToolTip(0, b.file);
        it->setIcon(0, IconProvider::icon(b.enabled ? QStringLiteral("breakpoint") : QStringLiteral("breakpoint-disabled")));
        it->setFlags(it->flags() | Qt::ItemIsUserCheckable);
        it->setCheckState(0, b.enabled ? Qt::Checked : Qt::Unchecked);
        it->setText(1, b.condition.isEmpty() ? tr("(no condition)") : b.condition);
        it->setText(2, tr("break always"));
        it->setData(0, Qt::UserRole, b.file);
        it->setData(0, Qt::UserRole + 1, b.line);
    }
    m_updating = false;
}
