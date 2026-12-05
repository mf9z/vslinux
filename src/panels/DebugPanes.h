#pragma once

#include "debug/Debugger.h"

#include <QSet>
#include <QWidget>

class QCheckBox;
class QLineEdit;
class QTreeWidget;
class QTreeWidgetItem;

// Locals / Autos style variable tree. Composite values printed by GDB
// ("{a = 1, b = {c = 2}}") are expanded into child rows. In Autos mode only
// the variables used on the current and previous line are shown, like VS.
class LocalsPane : public QWidget
{
    Q_OBJECT
public:
    explicit LocalsPane(bool autos = false, QWidget *parent = nullptr);
    void setVariables(const QVector<Variable> &vars);
    // Autos: identifiers that appear around the current statement.
    void setAutoNames(const QSet<QString> &names);

    static void addValueChildren(QTreeWidgetItem *item, const QString &value);
    // VS-style "Search (Ctrl+E)" row with search depth; filters `tree`.
    static QLineEdit *addSearchRow(QWidget *pane, QTreeWidget *tree, bool withDepth);

private:
    void rebuild();
    bool m_autos;
    QTreeWidget *m_tree;
    QVector<Variable> m_vars;
    QSet<QString> m_autoNames;
    QHash<QString, QString> m_previous; // highlight changed values in red, like VS
    QHash<QString, QString> m_changed;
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
    void rebuild();
    QTreeWidget *m_tree;
    QCheckBox *m_external;
    QVector<StackFrame> m_frames;
    int m_current = 0;
    QString m_program;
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
