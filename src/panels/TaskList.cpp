#include "TaskList.h"
#include "ToolWindowHeader.h"

#include "core/IconProvider.h"

#include <QFile>
#include <QFileInfo>
#include <QHeaderView>
#include <QRegularExpression>
#include <QToolBar>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QtConcurrent>

TaskList::TaskList(QWidget *parent)
    : QWidget(parent)
{
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);
    QToolBar *tb = ToolWindowHeader::makePaneToolbar(this);
    QAction *refresh = tb->addAction(tr("Refresh"));
    IconProvider::bind(refresh, QStringLiteral("refresh"));
    connect(refresh, &QAction::triggered, this, [this] { scan(m_files); });
    v->addWidget(tb);

    m_tree = new QTreeWidget(this);
    m_tree->setColumnCount(4);
    m_tree->setHeaderLabels({tr("Description"), tr("Project"), tr("File"), tr("Line")});
    m_tree->setRootIsDecorated(false);
    m_tree->setUniformRowHeights(true);
    m_tree->setSortingEnabled(true);
    m_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_tree->header()->setStretchLastSection(false);
    m_tree->setColumnWidth(1, 100);
    m_tree->setColumnWidth(2, 160);
    m_tree->setColumnWidth(3, 50);
    v->addWidget(m_tree, 1);

    connect(m_tree, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *it) {
        emit navigateRequested(it->data(0, Qt::UserRole).toString(), it->text(3).toInt(), 1);
    });
    connect(&m_watcher, &QFutureWatcher<QVector<TaskItem>>::finished, this, [this] {
        m_tree->setSortingEnabled(false);
        m_tree->clear();
        const auto results = m_watcher.future().results();
        for (const QVector<TaskItem> &items : results) {
            for (const TaskItem &t : items) {
                auto *it = new QTreeWidgetItem(m_tree);
                it->setText(0, t.token + QStringLiteral(": ") + t.description);
                it->setIcon(0, IconProvider::icon(t.token == u"TODO" ? QStringLiteral("task-list") : QStringLiteral("warning")));
                it->setText(2, QFileInfo(t.file).fileName());
                it->setToolTip(2, t.file);
                it->setText(3, QString::number(t.line));
                it->setData(0, Qt::UserRole, t.file);
            }
        }
        m_tree->setSortingEnabled(true);
    });
}

QVector<TaskItem> TaskList::scanFile(const QString &path)
{
    QVector<TaskItem> out;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly) || f.size() > 4 * 1024 * 1024)
        return out;
    static const QRegularExpression re(QStringLiteral(R"((?://|/\*)\s*(TODO|FIXME|HACK|UNDONE)\b:?\s*(.*?)\s*(?:\*/)?$)"));
    int line = 0;
    while (!f.atEnd()) {
        const QByteArray raw = f.readLine();
        ++line;
        if (!raw.contains("TODO") && !raw.contains("FIXME") && !raw.contains("HACK") && !raw.contains("UNDONE"))
            continue; // cheap pre-filter before the regex
        const auto m = re.match(QString::fromUtf8(raw).trimmed());
        if (m.hasMatch())
            out.append({m.captured(1), m.captured(2), path, line});
    }
    return out;
}

void TaskList::scan(const QStringList &files)
{
    m_files = files;
    if (m_watcher.isRunning())
        m_watcher.cancel();
    m_watcher.setFuture(QtConcurrent::mapped(m_files, &TaskList::scanFile));
}
