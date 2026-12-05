#pragma once

#include <QFutureWatcher>
#include <QWidget>

class QTreeWidget;

struct TaskItem
{
    QString token; // TODO, FIXME, HACK, UNDONE
    QString description;
    QString file;
    int line = 0;
};

// Scans solution files for TODO-style comments on a worker thread.
class TaskList : public QWidget
{
    Q_OBJECT
public:
    explicit TaskList(QWidget *parent = nullptr);
    void scan(const QStringList &files);

    static QVector<TaskItem> scanFile(const QString &path);

signals:
    void navigateRequested(const QString &file, int line, int column);

private:
    QTreeWidget *m_tree;
    QFutureWatcher<QVector<TaskItem>> m_watcher;
    QStringList m_files;
};
