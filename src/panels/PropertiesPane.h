#pragma once

#include <QWidget>

class Project;
class Solution;
class QComboBox;
class QLabel;
class QTreeWidget;
class QAction;

// Read-only property grid (VS "Properties" window) for the item selected in
// Solution Explorer: solution, project or file.
class PropertiesPane : public QWidget
{
    Q_OBJECT
public:
    explicit PropertiesPane(QWidget *parent = nullptr);

    void showSolution(const Solution *s);
    void showProject(const Project *p, const QString &solutionDir, const QString &config, const QString &platform);
    void showFile(const QString &path, const Project *owner);
    void clearProperties();

signals:
    void projectPropertiesRequested(const QString &project);

private:
    struct Prop
    {
        QString category, name, value, description;
    };
    void populate(const QString &title, const QString &type, const QVector<Prop> &props);

    QComboBox *m_object;
    QTreeWidget *m_grid;
    QLabel *m_descTitle;
    QLabel *m_desc;
    QAction *m_categorized;
    QAction *m_alpha;
    QVector<Prop> m_props;
    QString m_project;
    QString m_title, m_type;
};
