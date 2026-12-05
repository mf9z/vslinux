#pragma once

#include <QFutureWatcher>
#include <QWidget>

class QLabel;
class QTreeWidget;

struct FindHit
{
    QString file;
    int line = 0;
    int column = 0;
    QString text;
};

struct FindQuery
{
    QString pattern;
    bool caseSensitive = false;
    bool wholeWord = false;
    bool regex = false;
};

// "Find Results 1": parallel Find in Files over the solution or a folder.
class FindResults : public QWidget
{
    Q_OBJECT
public:
    explicit FindResults(QWidget *parent = nullptr);
    void start(const FindQuery &q, const QStringList &files, const QString &scopeLabel);

    static QVector<FindHit> searchFile(const QString &path, const FindQuery &q);

signals:
    void navigateRequested(const QString &file, int line, int column);

private:
    QTreeWidget *m_tree;
    QLabel *m_status;
    QFutureWatcher<QVector<FindHit>> m_watcher;
    QString m_title;
    int m_filesSearched = 0;
};
