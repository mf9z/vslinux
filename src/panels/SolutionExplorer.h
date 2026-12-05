#pragma once

#include <QWidget>

class Solution;
class QLineEdit;
class QTreeWidget;
class QTreeWidgetItem;
class QAction;

class SolutionExplorer : public QWidget
{
    Q_OBJECT
public:
    enum ItemKind { KindSolution = 1, KindProject, KindFilter, KindFile, KindFolder, KindReferences, KindReference };
    enum Roles { KindRole = Qt::UserRole + 1, PathRole, ProjectRole };

    explicit SolutionExplorer(QWidget *parent = nullptr);

    void setSolution(Solution *solution);
    void rebuild();
    void selectFile(const QString &path);
    void focusSearch();

signals:
    void openFileRequested(const QString &path);
    // action: build, rebuild, clean, buildSolution, rebuildSolution, cleanSolution,
    // addNewItem, addExistingItem, setStartup, removeProject, projectProperties,
    // newProject, existingProject, openTerminal, compileFile, solutionProperties
    void actionRequested(const QString &action, const QString &project, const QString &path);
    void selectionInfo(int kind, const QString &project, const QString &path);

private:
    void populateProject(QTreeWidgetItem *parent, class Project *p);
    void populateFolder(QTreeWidgetItem *parent, const QString &dir, const QString &project, int depth);
    void showContextMenu(const QPoint &pos);
    void applyFilter(const QString &text);
    void renameItem(QTreeWidgetItem *item);
    void deleteItem(QTreeWidgetItem *item);
    QTreeWidgetItem *findFileItem(QTreeWidgetItem *root, const QString &path) const;

    Solution *m_solution = nullptr;
    QTreeWidget *m_tree;
    QLineEdit *m_search;
    QAction *m_showAll;
    QAction *m_track;
    bool m_rebuilding = false;
};
