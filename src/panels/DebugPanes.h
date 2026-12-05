#pragma once

#include "debug/Debugger.h"

#include <QWidget>

class QTreeWidget;
class QTreeWidgetItem;

// Locals / Autos style variable tree. Composite values printed by GDB
// ("{a = 1, b = {c = 2}}") are expanded into child rows.
class LocalsPane : public QWidget
{
    Q_OBJECT
public:
    explicit LocalsPane(QWidget *parent = nullptr);
    void setVariables(const QVector<Variable> &vars);

    static void addValueChildren(QTreeWidgetItem *item, const QString &value);

private:
    QTreeWidget *m_tree;
    QHash<QString, QString> m_previous; // highlight changed values in red, like VS
};

class WatchPane : public QWidget
{
    Q_OBJECT
public:
    explicit WatchPane(Debugger *debugger, QWidget *parent = nullptr);
    void refresh();
    void addExpression(const QString &expr);

private:
    void ensureEmptyRow();
    Debugger *m_debugger;
    QTreeWidget *m_tree;
};

class CallStackPane : public QWidget
{
    Q_OBJECT
public:
    explicit CallStackPane(QWidget *parent = nullptr);
    void setFrames(const QVector<StackFrame> &frames, int current, const QString &program);

signals:
    void frameActivated(int level);

private:
    QTreeWidget *m_tree;
};

class BreakpointsPane : public QWidget
{
    Q_OBJECT
public:
    explicit BreakpointsPane(QWidget *parent = nullptr);
    void refresh();

signals:
    void navigateRequested(const QString &file, int line, int column);

private:
    QTreeWidget *m_tree;
    bool m_updating = false;
};
