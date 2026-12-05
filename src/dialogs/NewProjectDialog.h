#pragma once

#include <QDialog>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QStackedWidget;
class QPushButton;
struct ProjectTemplate;

// "Create a new project" -> "Configure your new project", as in VS 2022.
// In addToSolution mode the project is created inside an existing solution
// directory and the .nproj path is returned instead of a .nsln.
class NewProjectDialog : public QDialog
{
    Q_OBJECT
public:
    explicit NewProjectDialog(QWidget *parent = nullptr, const QString &solutionDir = {});
    QString createdPath() const { return m_created; }

private:
    void filterTemplates();
    void goToConfigure();
    void updateLocationHint();
    void create();
    const ProjectTemplate *selectedTemplate() const;

    QString m_solutionDir;
    QStackedWidget *m_pages;
    QLineEdit *m_search;
    QComboBox *m_lang, *m_platform, *m_type;
    QListWidget *m_templates;
    QListWidget *m_recentTemplates;
    QLabel *m_cfgTemplate;
    QLineEdit *m_name, *m_location, *m_solution;
    QCheckBox *m_sameDir;
    QLabel *m_hint;
    QPushButton *m_next, *m_back, *m_create;
    QString m_created;
};
