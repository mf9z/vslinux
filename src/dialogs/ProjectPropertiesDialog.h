#pragma once

#include "project/Solution.h"

#include <QDialog>
#include <QMap>

class QCheckBox;
class QComboBox;
class QFormLayout;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QStackedWidget;
class QTreeWidget;

// "<Project> Property Pages": Configuration/Platform selectors and a tree of
// pages, modelled on VS's C++ property pages but mapped to GCC options.
class ProjectPropertiesDialog : public QDialog
{
    Q_OBJECT
public:
    ProjectPropertiesDialog(Project *project, Solution *solution, const QString &configuration,
                            const QString &platform, QWidget *parent = nullptr);

private:
    QFormLayout *page(const QString &path);
    void loadProject();
    void loadConfig(const QString &config);
    void storeConfig(const QString &config);
    void storeProject(Project &p);
    bool applyChanges();
    void updateCommandLine();

    Project *m_project;
    Solution *m_solution;
    QString m_platform;
    QString m_currentConfig;
    QMap<QString, BuildConfiguration> m_configs; // working copies

    QComboBox *m_config, *m_platformBox;
    QTreeWidget *m_tree;
    QStackedWidget *m_stack;
    QPushButton *m_apply;

    // General
    QLineEdit *m_targetName, *m_outDir, *m_intDir;
    QComboBox *m_type, *m_cxxStd, *m_cStd;
    // C/C++
    QLineEdit *m_includes, *m_defines, *m_cfgDefines, *m_extraCompile;
    QComboBox *m_warn, *m_opt;
    QCheckBox *m_werror, *m_debugInfo, *m_sanitize;
    // Linker
    QLineEdit *m_libDirs, *m_libs, *m_extraLink, *m_deps;
    // Debugging
    QLineEdit *m_args, *m_workDir;
    QPlainTextEdit *m_cmdPreview = nullptr;
};
