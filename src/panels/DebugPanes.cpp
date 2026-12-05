#include "DebugPanes.h"
#include "ToolWindowHeader.h"

#include "core/IconProvider.h"
#include "debug/BreakpointStore.h"

#include <QFileInfo>
#include <QHeaderView>
#include <QToolBar>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

QTreeWidget *makeTree(QWidget *parent, const QStringList &headers)
{
    auto *t = new QTreeWidget(parent);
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

} // namespace

// ------------------------------------------------------------------ Locals

LocalsPane::LocalsPane(QWidget *parent)
    : QWidget(parent)
{
    auto *v = paneLayout(this);
    m_tree = makeTree(this, {tr("Name"), tr("Value"), tr("Type")});
    m_tree->setColumnWidth(0, 160);
    m_tree->setColumnWidth(1, 260);
    v->addWidget(m_tree);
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
    QSet<QString> expanded;
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i)
        if (m_tree->topLevelItem(i)->isExpanded())
            expanded.insert(m_tree->topLevelItem(i)->text(0));
    m_tree->setUpdatesEnabled(false);
    m_tree->clear();
    QHash<QString, QString> now;
    for (const Variable &var : vars) {
        // Compiler-generated range-for temporaries; VS doesn't show these.
        if (var.name.startsWith(QStringLiteral("__for_")))
            continue;
        auto *it = new QTreeWidgetItem(m_tree);
        it->setText(0, var.name);
        it->setText(1, var.value);
        it->setText(2, var.type);
        it->setToolTip(1, var.value);
        it->setIcon(0, IconProvider::icon(QStringLiteral("variable")));
        if (m_previous.contains(var.name) && m_previous.value(var.name) != var.value)
            it->setForeground(1, QColor(0xF4, 0x47, 0x47));
        addValueChildren(it, var.value);
        if (expanded.contains(var.name))
            it->setExpanded(true);
        now.insert(var.name, var.value);
    }
    m_previous = now;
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
            it->setForeground(1, ok ? QBrush() : QBrush(QColor(0xF4, 0x47, 0x47)));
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
    v->addWidget(m_tree);
    connect(m_tree, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *it) {
        emit frameActivated(it->data(0, Qt::UserRole).toInt());
    });
}

void CallStackPane::setFrames(const QVector<StackFrame> &frames, int current, const QString &program)
{
    m_tree->clear();
    const QString module = QFileInfo(program).fileName();
    for (const StackFrame &f : frames) {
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
            it->setForeground(1, QColor(0x80, 0x80, 0x80));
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
