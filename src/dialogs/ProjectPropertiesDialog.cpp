#include "ProjectPropertiesDialog.h"

#include "build/BuildManager.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSplitter>
#include <QStackedWidget>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

QStringList splitList(const QString &s)
{
    QStringList out;
    for (const QString &part : s.split(u';', Qt::SkipEmptyParts)) {
        const QString t = part.trimmed();
        if (!t.isEmpty())
            out << t;
    }
    return out;
}

QString joinList(const QStringList &l)
{
    return l.join(QStringLiteral(";"));
}

} // namespace

ProjectPropertiesDialog::ProjectPropertiesDialog(Project *project, Solution *solution, const QString &configuration,
                                                 const QString &platform, QWidget *parent)
    : QDialog(parent)
    , m_project(project)
    , m_solution(solution)
    , m_platform(platform)
{
    setWindowTitle(tr("%1 Property Pages").arg(project->name));
    resize(900, 600);
    m_project->ensureDefaultConfigurations();
    m_configs = m_project->configurations;

    auto *v = new QVBoxLayout(this);
    auto *top = new QHBoxLayout;
    top->addWidget(new QLabel(tr("Configuration:"), this));
    m_config = new QComboBox(this);
    m_config->addItems(m_configs.keys());
    m_config->setCurrentText(configuration);
    m_config->setMinimumWidth(180);
    top->addWidget(m_config);
    top->addSpacing(24);
    top->addWidget(new QLabel(tr("Platform:"), this));
    m_platformBox = new QComboBox(this);
    m_platformBox->addItems(solution ? solution->platformNames : QStringList{QStringLiteral("x64"), QStringLiteral("x86")});
    m_platformBox->setCurrentText(platform);
    m_platformBox->setMinimumWidth(120);
    top->addWidget(m_platformBox);
    top->addStretch();
    v->addLayout(top);

    auto *split = new QSplitter(this);
    m_tree = new QTreeWidget(split);
    m_tree->setHeaderHidden(true);
    m_tree->setObjectName(QStringLiteral("OptionsTree"));
    m_stack = new QStackedWidget(split);
    split->addWidget(m_tree);
    split->addWidget(m_stack);
    split->setSizes({230, 670});
    v->addWidget(split, 1);

    // ---- General
    {
        QFormLayout *f = page(QStringLiteral("Configuration Properties/General"));
        m_outDir = new QLineEdit;
        m_intDir = new QLineEdit;
        m_targetName = new QLineEdit;
        m_type = new QComboBox;
        m_type->addItems({tr("Application (executable)"), tr("Static library (.a)"), tr("Dynamic library (.so)")});
        m_cxxStd = new QComboBox;
        m_cxxStd->addItems({QStringLiteral("c++11"), QStringLiteral("c++14"), QStringLiteral("c++17"), QStringLiteral("c++20"),
                            QStringLiteral("c++23"), QStringLiteral("c++26"), QStringLiteral("gnu++17"), QStringLiteral("gnu++20"),
                            QStringLiteral("gnu++23")});
        m_cStd = new QComboBox;
        m_cStd->addItems({QStringLiteral("c89"), QStringLiteral("c99"), QStringLiteral("c11"), QStringLiteral("c17"),
                          QStringLiteral("c23"), QStringLiteral("gnu11"), QStringLiteral("gnu17"), QStringLiteral("gnu23")});
        f->addRow(tr("Output Directory"), m_outDir);
        f->addRow(tr("Intermediate Directory"), m_intDir);
        f->addRow(tr("Target Name"), m_targetName);
        f->addRow(tr("Configuration Type"), m_type);
        f->addRow(tr("C++ Language Standard"), m_cxxStd);
        f->addRow(tr("C Language Standard"), m_cStd);
        auto *macros = new QLabel(tr("Macros: $(SolutionDir) $(ProjectDir) $(ProjectName) $(Configuration) $(Platform)"));
        macros->setObjectName(QStringLiteral("MutedLabel"));
        f->addRow(macros);
    }
    // ---- C/C++
    {
        QFormLayout *f = page(QStringLiteral("Configuration Properties/C∕C++/General"));
        m_includes = new QLineEdit;
        m_includes->setPlaceholderText(tr("dir1;dir2  (relative to the project directory)"));
        m_warn = new QComboBox;
        m_warn->addItems({tr("Turn Off All Warnings (-w)"), tr("Default"), tr("All Warnings (-Wall)"),
                          tr("Extra Warnings (-Wall -Wextra)"), tr("Pedantic (-Wall -Wextra -Wpedantic)")});
        m_werror = new QCheckBox(tr("Treat Warnings As Errors (-Werror)"));
        f->addRow(tr("Additional Include Directories"), m_includes);
        f->addRow(tr("Warning Level"), m_warn);
        f->addRow(m_werror);
    }
    {
        QFormLayout *f = page(QStringLiteral("Configuration Properties/C∕C++/Optimization"));
        m_opt = new QComboBox;
        m_opt->addItems({tr("Disabled (-O0)"), tr("Optimize for Debugging (-Og)"), tr("Minimize Size (-Os)"),
                         tr("Optimize (-O1)"), tr("Maximize Speed (-O2)"), tr("Full Optimization (-O3)")});
        m_debugInfo = new QCheckBox(tr("Generate Debug Information (-g)"));
        m_sanitize = new QCheckBox(tr("Enable AddressSanitizer + UBSan (-fsanitize=address,undefined)"));
        f->addRow(tr("Optimization"), m_opt);
        f->addRow(m_debugInfo);
        f->addRow(m_sanitize);
    }
    {
        QFormLayout *f = page(QStringLiteral("Configuration Properties/C∕C++/Preprocessor"));
        m_defines = new QLineEdit;
        m_defines->setPlaceholderText(QStringLiteral("NAME;NAME=value"));
        m_cfgDefines = new QLineEdit;
        m_cfgDefines->setPlaceholderText(QStringLiteral("_DEBUG"));
        f->addRow(tr("Preprocessor Definitions (all configurations)"), m_defines);
        f->addRow(tr("Preprocessor Definitions (this configuration)"), m_cfgDefines);
    }
    {
        QFormLayout *f = page(QStringLiteral("Configuration Properties/C∕C++/Command Line"));
        m_cmdPreview = new QPlainTextEdit;
        m_cmdPreview->setReadOnly(true);
        m_cmdPreview->setMaximumHeight(160);
        m_extraCompile = new QLineEdit;
        f->addRow(tr("All Options:"), m_cmdPreview);
        f->addRow(tr("Additional Options"), m_extraCompile);
    }
    // ---- Linker
    {
        QFormLayout *f = page(QStringLiteral("Configuration Properties/Linker/General"));
        m_libDirs = new QLineEdit;
        m_libDirs->setPlaceholderText(tr("dir1;dir2"));
        m_deps = new QLineEdit;
        m_deps->setPlaceholderText(tr("Projects in this solution this project links against"));
        f->addRow(tr("Additional Library Directories"), m_libDirs);
        f->addRow(tr("Project Dependencies"), m_deps);
    }
    {
        QFormLayout *f = page(QStringLiteral("Configuration Properties/Linker/Input"));
        m_libs = new QLineEdit;
        m_libs->setPlaceholderText(QStringLiteral("m;pthread;dl"));
        f->addRow(tr("Additional Dependencies (-l)"), m_libs);
    }
    {
        QFormLayout *f = page(QStringLiteral("Configuration Properties/Linker/Command Line"));
        m_extraLink = new QLineEdit;
        f->addRow(tr("Additional Options"), m_extraLink);
    }
    // ---- Debugging
    {
        QFormLayout *f = page(QStringLiteral("Configuration Properties/Debugging"));
        m_args = new QLineEdit;
        m_workDir = new QLineEdit;
        f->addRow(tr("Command Arguments"), m_args);
        f->addRow(tr("Working Directory"), m_workDir);
        auto *dbg = new QLabel(tr("Debugger to launch: Local GDB Debugger"));
        dbg->setObjectName(QStringLiteral("MutedLabel"));
        f->addRow(dbg);
    }
    m_tree->expandAll();
    connect(m_tree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *cur) {
        while (cur && cur->data(0, Qt::UserRole).toInt() < 0 && cur->childCount())
            cur = cur->child(0);
        if (cur && cur->data(0, Qt::UserRole).toInt() >= 0)
            m_stack->setCurrentIndex(cur->data(0, Qt::UserRole).toInt());
        updateCommandLine();
    });
    m_tree->setCurrentItem(m_tree->topLevelItem(0)->child(0));

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::Apply, this);
    m_apply = buttons->button(QDialogButtonBox::Apply);
    v->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, [this] {
        if (applyChanges())
            accept();
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_apply, &QPushButton::clicked, this, &ProjectPropertiesDialog::applyChanges);

    loadProject();
    m_currentConfig = m_config->currentText();
    loadConfig(m_currentConfig);
    connect(m_config, &QComboBox::currentTextChanged, this, [this](const QString &c) {
        storeConfig(m_currentConfig);
        m_currentConfig = c;
        loadConfig(c);
    });
    connect(m_platformBox, &QComboBox::currentTextChanged, this, [this](const QString &p) {
        m_platform = p;
        updateCommandLine();
    });
}

QFormLayout *ProjectPropertiesDialog::page(const QString &path)
{
    const QStringList parts = path.split(u'/');
    QTreeWidgetItem *parent = nullptr;
    for (const QString &part : parts) {
        QTreeWidgetItem *found = nullptr;
        const int n = parent ? parent->childCount() : m_tree->topLevelItemCount();
        for (int i = 0; i < n; ++i) {
            QTreeWidgetItem *c = parent ? parent->child(i) : m_tree->topLevelItem(i);
            if (c->text(0) == part)
                found = c;
        }
        if (!found) {
            found = parent ? new QTreeWidgetItem(parent, {part}) : new QTreeWidgetItem(m_tree, {part});
            found->setData(0, Qt::UserRole, -1);
        }
        parent = found;
    }
    auto *w = new QWidget;
    auto *f = new QFormLayout(w);
    f->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    f->setVerticalSpacing(8);
    parent->setData(0, Qt::UserRole, m_stack->addWidget(w));
    return f;
}

void ProjectPropertiesDialog::loadProject()
{
    const Project &p = *m_project;
    m_outDir->setText(p.outputDir);
    m_intDir->setText(p.intermediateDir);
    m_targetName->setText(p.targetName);
    m_type->setCurrentIndex(int(p.type));
    m_cxxStd->setCurrentText(p.cxxStandard);
    m_cStd->setCurrentText(p.cStandard);
    m_includes->setText(joinList(p.includeDirs));
    static const QStringList warnLevels = {QStringLiteral("none"), QStringLiteral("default"), QStringLiteral("all"),
                                           QStringLiteral("extra"), QStringLiteral("pedantic")};
    m_warn->setCurrentIndex(qMax(0, warnLevels.indexOf(p.warningLevel)));
    m_werror->setChecked(p.warningsAsErrors);
    m_defines->setText(joinList(p.defines));
    m_libDirs->setText(joinList(p.libraryDirs));
    m_libs->setText(joinList(p.libraries));
    m_deps->setText(joinList(p.dependencies));
    m_args->setText(p.debugArguments);
    m_workDir->setText(p.workingDirectory);
    m_cStd->setEnabled(true);
}

static const QStringList kOptLevels = {QStringLiteral("-O0"), QStringLiteral("-Og"), QStringLiteral("-Os"),
                                       QStringLiteral("-O1"), QStringLiteral("-O2"), QStringLiteral("-O3")};

void ProjectPropertiesDialog::loadConfig(const QString &config)
{
    const BuildConfiguration c = m_configs.value(config);
    m_opt->setCurrentIndex(qMax(0, kOptLevels.indexOf(c.optimization)));
    m_debugInfo->setChecked(c.debugInfo);
    m_sanitize->setChecked(c.sanitizers);
    m_cfgDefines->setText(joinList(c.defines));
    m_extraCompile->setText(c.extraCompilerFlags);
    m_extraLink->setText(c.extraLinkerFlags);
    updateCommandLine();
}

void ProjectPropertiesDialog::storeConfig(const QString &config)
{
    if (config.isEmpty())
        return;
    BuildConfiguration &c = m_configs[config];
    c.optimization = kOptLevels.value(m_opt->currentIndex(), QStringLiteral("-O0"));
    c.debugInfo = m_debugInfo->isChecked();
    c.sanitizers = m_sanitize->isChecked();
    c.defines = splitList(m_cfgDefines->text());
    c.extraCompilerFlags = m_extraCompile->text().trimmed();
    c.extraLinkerFlags = m_extraLink->text().trimmed();
}

void ProjectPropertiesDialog::storeProject(Project &p)
{
    static const QStringList warnLevels = {QStringLiteral("none"), QStringLiteral("default"), QStringLiteral("all"),
                                           QStringLiteral("extra"), QStringLiteral("pedantic")};
    p.outputDir = m_outDir->text().trimmed();
    p.intermediateDir = m_intDir->text().trimmed();
    p.targetName = m_targetName->text().trimmed().isEmpty() ? QStringLiteral("$(ProjectName)") : m_targetName->text().trimmed();
    p.type = Project::Type(m_type->currentIndex());
    p.cxxStandard = m_cxxStd->currentText();
    p.cStandard = m_cStd->currentText();
    p.includeDirs = splitList(m_includes->text());
    p.warningLevel = warnLevels.value(m_warn->currentIndex(), QStringLiteral("all"));
    p.warningsAsErrors = m_werror->isChecked();
    p.defines = splitList(m_defines->text());
    p.libraryDirs = splitList(m_libDirs->text());
    p.libraries = splitList(m_libs->text());
    p.dependencies = splitList(m_deps->text());
    p.debugArguments = m_args->text();
    p.workingDirectory = m_workDir->text().trimmed();
}

bool ProjectPropertiesDialog::applyChanges()
{
    storeConfig(m_currentConfig);
    storeProject(*m_project);
    m_project->configurations = m_configs;
    QString err;
    if (!m_project->save(&err)) {
        QMessageBox::warning(this, windowTitle(), tr("Could not save project: %1").arg(err));
        return false;
    }
    if (m_solution)
        m_solution->notifyChanged();
    updateCommandLine();
    return true;
}

void ProjectPropertiesDialog::updateCommandLine()
{
    if (!m_cmdPreview)
        return;
    // Build the preview from a scratch copy that reflects unsaved edits.
    Project tmp = *m_project;
    storeProject(tmp);
    QMap<QString, BuildConfiguration> configs = m_configs;
    {
        BuildConfiguration &c = configs[m_currentConfig];
        c.optimization = kOptLevels.value(m_opt->currentIndex(), QStringLiteral("-O0"));
        c.debugInfo = m_debugInfo->isChecked();
        c.sanitizers = m_sanitize->isChecked();
        c.defines = splitList(m_cfgDefines->text());
        c.extraCompilerFlags = m_extraCompile->text().trimmed();
    }
    tmp.configurations = configs;
    const QString solDir = m_solution ? m_solution->directory() : tmp.directory();
    const bool c = tmp.language == Project::Language::C;
    const QStringList flags = BuildManager::compileFlags(tmp, m_currentConfig, m_platform, solDir, c);
    m_cmdPreview->setPlainText(flags.join(u' '));
}
