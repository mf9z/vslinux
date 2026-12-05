#include "FindResults.h"
#include "ToolWindowHeader.h"

#include "core/IconProvider.h"

#include <QFile>
#include <QFileInfo>
#include <QHeaderView>
#include <QLabel>
#include <QRegularExpression>
#include <QToolBar>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QtConcurrent>

FindResults::FindResults(QWidget *parent)
    : QWidget(parent)
{
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);
    QToolBar *tb = ToolWindowHeader::makePaneToolbar(this);
    QAction *stop = tb->addAction(tr("Stop Find"));
    IconProvider::bind(stop, QStringLiteral("stop"));
    connect(stop, &QAction::triggered, this, [this] { m_watcher.cancel(); });
    QAction *collapse = tb->addAction(tr("Collapse All"));
    IconProvider::bind(collapse, QStringLiteral("collapse-all"));
    m_status = new QLabel(tb);
    tb->addWidget(m_status);
    v->addWidget(tb);

    m_tree = new QTreeWidget(this);
    m_tree->setHeaderHidden(true);
    m_tree->setUniformRowHeights(true);
    v->addWidget(m_tree, 1);
    connect(collapse, &QAction::triggered, m_tree, &QTreeWidget::collapseAll);
    connect(m_tree, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *it) {
        const QString file = it->data(0, Qt::UserRole).toString();
        if (!file.isEmpty())
            emit navigateRequested(file, it->data(0, Qt::UserRole + 1).toInt(), it->data(0, Qt::UserRole + 2).toInt());
    });
    connect(&m_watcher, &QFutureWatcher<QVector<FindHit>>::finished, this, [this] {
        int lines = 0, files = 0;
        m_tree->setUpdatesEnabled(false);
        const auto results = m_watcher.future().results();
        for (const QVector<FindHit> &hits : results) {
            if (hits.isEmpty())
                continue;
            ++files;
            auto *fileItem = new QTreeWidgetItem(m_tree);
            fileItem->setText(0, hits.first().file);
            fileItem->setIcon(0, IconProvider::icon(QStringLiteral("file")));
            for (const FindHit &h : hits) {
                auto *it = new QTreeWidgetItem(fileItem);
                it->setText(0, QStringLiteral("%1(%2,%3): %4").arg(QFileInfo(h.file).fileName()).arg(h.line).arg(h.column).arg(h.text.trimmed()));
                it->setData(0, Qt::UserRole, h.file);
                it->setData(0, Qt::UserRole + 1, h.line);
                it->setData(0, Qt::UserRole + 2, h.column);
                ++lines;
            }
            fileItem->setExpanded(true);
        }
        m_tree->setUpdatesEnabled(true);
        m_status->setText(tr("  Matching lines: %1    Matching files: %2    Total files searched: %3")
                              .arg(lines).arg(files).arg(m_filesSearched));
    });
}

QVector<FindHit> FindResults::searchFile(const QString &path, const FindQuery &q)
{
    QVector<FindHit> out;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly) || f.size() > 8 * 1024 * 1024)
        return out;
    QString pattern = q.regex ? q.pattern : QRegularExpression::escape(q.pattern);
    if (q.wholeWord)
        pattern = QStringLiteral("\\b") + pattern + QStringLiteral("\\b");
    const QRegularExpression re(pattern, q.caseSensitive ? QRegularExpression::NoPatternOption
                                                         : QRegularExpression::CaseInsensitiveOption);
    if (!re.isValid())
        return out;
    const QByteArray needle = q.pattern.toUtf8();
    const bool cheapFilter = !q.regex && q.caseSensitive;
    int line = 0;
    while (!f.atEnd()) {
        const QByteArray raw = f.readLine();
        ++line;
        if (cheapFilter && !raw.contains(needle))
            continue;
        const QString text = QString::fromUtf8(raw);
        const auto m = re.match(text);
        if (m.hasMatch())
            out.append({path, line, int(m.capturedStart()) + 1, text});
        if (out.size() > 5000)
            break;
    }
    return out;
}

void FindResults::start(const FindQuery &q, const QStringList &files, const QString &scopeLabel)
{
    if (m_watcher.isRunning()) {
        m_watcher.cancel();
        m_watcher.waitForFinished();
    }
    m_tree->clear();
    m_filesSearched = int(files.size());
    m_status->setText(tr("  Find all \"%1\", %2 ...").arg(q.pattern, scopeLabel));
    m_watcher.setFuture(QtConcurrent::mapped(files, [q](const QString &f) { return searchFile(f, q); }));
}
