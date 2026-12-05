#pragma once

#include <QFrame>
#include <QPointer>

class QAction;
class QLineEdit;
class QListWidget;
class QMenuBar;

// Ctrl+Q feature search: a popup listing every menu command (with its menu
// path and shortcut) filtered by fuzzy subsequence match.
class CommandSearch : public QFrame
{
    Q_OBJECT
public:
    CommandSearch(QMenuBar *menus, QWidget *parent);
    void popup(const QPoint &globalTopLeft, int width);

protected:
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    struct Entry
    {
        QPointer<QAction> action;
        QString path;
        QString text;
    };
    void collect();
    void filter(const QString &text);
    void triggerCurrent();

    QMenuBar *m_menus;
    QLineEdit *m_input;
    QListWidget *m_list;
    QVector<Entry> m_entries;
};
