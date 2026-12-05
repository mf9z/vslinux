// MainWindow behaviour: solutions and sessions, building, running and
// debugging, and the glue between tool windows and editors.

#include "MainWindow.h"

#include "CommandSearch.h"
#include "TitleBar.h"
#include "build/DiagnosticParser.h"
#include "build/Runner.h"
#include "core/IconProvider.h"
#include "core/Settings.h"
#include "debug/BreakpointStore.h"
#include "dialogs/AddNewItemDialog.h"
#include "dialogs/FindInFilesDialog.h"
#include "dialogs/NewProjectDialog.h"
#include "dialogs/OptionsDialog.h"
#include "dialogs/ProjectPropertiesDialog.h"
#include "dialogs/StartWindow.h"
#include "editor/CodeEditor.h"
#include "editor/DocumentTabs.h"
#include "editor/EditorView.h"
#include "panels/DebugPanes.h"
#include "panels/ErrorList.h"
#include "panels/FindResults.h"
#include "panels/OutputPane.h"
#include "panels/PropertiesPane.h"
#include "panels/SolutionExplorer.h"
#include "panels/TaskList.h"
#include "panels/TerminalPane.h"
#include "project/Solution.h"
#include "core/Updater.h"

#include <QAction>
#include <QApplication>
#include <QDesktopServices>
#include <QUrl>
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextDocument>
#include <QCloseEvent>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDialogButtonBox>
#include <QDirIterator>
#include <QDockWidget>
#include <QFileDialog>
#include <QFileInfo>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QProcess>
#include <QProgressBar>
#include <QStatusBar>
#include <QStyle>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QToolTip>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {

QString sessionKey(const QString &solutionPath)
{
    return QStringLiteral("session/")
           + QString::fromLatin1(QCryptographicHash::hash(solutionPath.toUtf8(), QCryptographicHash::Md5).toHex().left(16));
}

// Connects a functor that runs once and then disconnects itself.
template<typename Sender, typename Signal, typename Fn>
void connectOnce(Sender *sender, Signal signal, QObject *context, Fn fn)
{
    auto conn = std::make_shared<QMetaObject::Connection>();
    *conn = QObject::connect(sender, signal, context, [conn, fn](auto &&...args) {
        QObject::disconnect(*conn);
        fn(std::forward<decltype(args)>(args)...);
    });
}

QStringList allProjectFiles(const Project &p)
{
    QStringList out;
    out.reserve(p.files.size());
    for (const ProjectFile &f : p.files)
        out << p.absolutePath(f.path);
    return out;
}

} // namespace

// ------------------------------------------------------------------ opening

bool MainWindow::showStartWindow()
{
    StartWindow dlg(isVisible() ? this : nullptr);
    if (dlg.exec() != QDialog::Accepted)
        return false;
    switch (dlg.choice()) {
    case StartWindow::Choice::OpenRecent:
    case StartWindow::Choice::OpenSolution:
    case StartWindow::Choice::OpenFolder:
        openPath(dlg.path());
        break;
    case StartWindow::Choice::NewProject:
        newProject();
        break;
    default:
        break;
    }
    return true;
}

bool MainWindow::openPath(const QString &path)
{
    const QFileInfo fi(path);
    if (!fi.exists()) {
        QMessageBox::warning(this, QStringLiteral("Visual Studio Linux"), tr("'%1' could not be found.").arg(path));
        Settings::instance().removeRecent(QStringLiteral("solutions"), path);
        Settings::instance().removeRecent(QStringLiteral("files"), path);
        return false;
    }
    if (fi.isDir())
        return openFolder(fi.absoluteFilePath());
    const QString suffix = fi.suffix().toLower();
    if (suffix == u"nsln" || suffix == u"nproj")
        return openSolutionFile(fi.absoluteFilePath());
    return openFile(fi.absoluteFilePath()) != nullptr;
}

bool MainWindow::openSolutionFile(const QString &path)
{
    if (!closeSolution())
        return false;
    auto s = std::make_unique<Solution>();
    QString err;
    if (path.endsWith(QStringLiteral(".nproj"), Qt::CaseInsensitive)) {
        // Opening a bare project wraps it in an in-memory solution next to it.
        auto p = std::make_unique<Project>();
        if (!p->load(path, &err)) {
            QMessageBox::critical(this, QStringLiteral("Visual Studio Linux"), tr("The project could not be loaded.\n\n%1").arg(err));
            return false;
        }
        s->name = p->name;
        s->filePath = p->directory() + u'/' + p->name + QStringLiteral(".nsln");
        s->startupProject = p->name;
        s->addProject(std::move(p));
    } else if (!s->load(path, &err)) {
        QMessageBox::critical(this, QStringLiteral("Visual Studio Linux"), tr("The solution could not be loaded.\n\n%1").arg(err));
        return false;
    } else if (!err.isEmpty()) {
        m_output->append(QStringLiteral("General"), err);
    }
    adoptSolution(std::move(s));
    Settings::instance().pushRecent(QStringLiteral("solutions"), path);
    restoreSession();
    return true;
}

bool MainWindow::openFolder(const QString &dir)
{
    if (!closeSolution())
        return false;
    auto s = std::make_unique<Solution>();
    if (!s->openFolder(dir)) {
        QMessageBox::warning(this, QStringLiteral("Visual Studio Linux"), tr("Could not open folder '%1'.").arg(dir));
        return false;
    }
    adoptSolution(std::move(s));
    Settings::instance().pushRecent(QStringLiteral("solutions"), dir);
    restoreSession();
    return true;
}

EditorView *MainWindow::openFile(const QString &path, int line, int column)
{
    EditorView *v = m_docs->openFile(path, line, column);
    if (v && !m_restoringSession)
        Settings::instance().pushRecent(QStringLiteral("files"), QFileInfo(path).absoluteFilePath());
    return v;
}

bool MainWindow::closeSolution()
{
    if (m_debugger->isActive()) {
        if (QMessageBox::question(this, QStringLiteral("Visual Studio Linux"), tr("Do you want to stop debugging?")) != QMessageBox::Yes)
            return false;
        m_debugger->stop();
    }
    if (m_build->isBusy())
        m_build->cancel();
    saveSession();
    if (!m_docs->confirmCloseAll())
        return false;
    m_docs->closeAll();
    if (!m_solution)
        return true;
    m_explorer->setSolution(nullptr);
    m_errors->clearBuild();
    m_tasks->scan({});
    m_properties->clearProperties();
    m_solution.reset();
    m_selectedProject.clear();
    m_selKind = 0;
    updateTitle();
    updateConfigCombos();
    updateActions();
    return true;
}

void MainWindow::adoptSolution(std::unique_ptr<Solution> s)
{
    m_solution = std::move(s);
    m_solution->setParent(nullptr);
    connect(m_solution.get(), &Solution::changed, this, &MainWindow::onSolutionChanged);
    m_explorer->setSolution(m_solution.get());
    m_terminal->setWorkingDirectory(m_solution->directory());
    m_properties->showSolution(m_solution.get());
    QStringList files;
    for (const auto &p : m_solution->projects())
        files << allProjectFiles(*p);
    m_tasks->scan(files);
    updateTitle();
    updateConfigCombos();
    updateActions();
    setStatus(tr("Ready"));
}

void MainWindow::onSolutionChanged()
{
    for (EditorView *v : m_docs->views())
        if (Project *p = m_solution ? m_solution->projectForFile(v->filePath()) : nullptr)
            v->setProjectName(p->name);
    updateTitle();
    updateActions();
}

void MainWindow::updateTitle()
{
    QString name;
    if (m_solution)
        name = m_solution->name;
    const QString doc = m_docs->currentView() ? m_docs->currentView()->displayName() : QString();
    QString title = name.isEmpty() ? (doc.isEmpty() ? QString() : doc + QStringLiteral(" - ")) : name + QStringLiteral(" - ");
    if (m_debugger->isActive())
        title += m_debugger->state() == Debugger::State::Paused ? tr("Visual Studio Linux (Debugging)") : tr("Visual Studio Linux (Running)");
    else
        title += QStringLiteral("Visual Studio Linux");
    setWindowTitle(title);
    m_titleBar->setSolutionName(name);
}

void MainWindow::updateConfigCombos()
{
    const QStringList cfgs = m_solution ? m_solution->configurationNames : QStringList{QStringLiteral("Debug"), QStringLiteral("Release")};
    const QStringList plats = m_solution ? m_solution->platformNames : QStringList{QStringLiteral("x64"), QStringLiteral("x86")};
    const QString cfg = m_config, plat = m_platform;
    {
        QSignalBlocker b1(m_configBox), b2(m_platformBox);
        m_configBox->clear();
        m_configBox->addItems(cfgs);
        m_platformBox->clear();
        m_platformBox->addItems(plats);
    }
    m_configBox->setCurrentIndex(qMax(0, cfgs.indexOf(cfg)));
    m_platformBox->setCurrentIndex(qMax(0, plats.indexOf(plat)));
    m_config = m_configBox->currentText();
    m_platform = m_platformBox->currentText();
}

void MainWindow::saveSession()
{
    if (!m_solution)
        return;
    const QString key = sessionKey(m_solution->filePath.isEmpty() ? m_solution->directory() : m_solution->filePath);
    QStringList files;
    for (EditorView *v : m_docs->views())
        if (!v->isUntitled())
            files << v->filePath() + u'|' + QString::number(v->editor()->currentLine());
    QSettings &raw = Settings::instance().raw();
    raw.setValue(key + QStringLiteral("/files"), files);
    raw.setValue(key + QStringLiteral("/current"), m_docs->currentView() ? m_docs->currentView()->filePath() : QString());
    raw.setValue(key + QStringLiteral("/config"), m_config);
    raw.setValue(key + QStringLiteral("/platform"), m_platform);
}

void MainWindow::restoreSession()
{
    if (!m_solution)
        return;
    const QString key = sessionKey(m_solution->filePath.isEmpty() ? m_solution->directory() : m_solution->filePath);
    QSettings &raw = Settings::instance().raw();
    const QString cfg = raw.value(key + QStringLiteral("/config")).toString();
    const QString plat = raw.value(key + QStringLiteral("/platform")).toString();
    if (!cfg.isEmpty())
        m_configBox->setCurrentText(cfg);
    if (!plat.isEmpty())
        m_platformBox->setCurrentText(plat);
    if (!Settings::flag(QStringLiteral("env/restoreSession")))
        return;
    m_restoringSession = true;
    const QStringList files = raw.value(key + QStringLiteral("/files")).toStringList();
    for (const QString &entry : files) {
        const QString path = entry.section(u'|', 0, -2);
        const int line = entry.section(u'|', -1).toInt();
        if (QFileInfo::exists(path))
            m_docs->openFile(path, line, 1);
    }
    const QString current = raw.value(key + QStringLiteral("/current")).toString();
    if (EditorView *v = m_docs->viewFor(current))
        m_docs->setCurrentWidget(v);
    m_restoringSession = false;
    // A fresh solution with nothing open: show the startup project's first source.
    if (files.isEmpty()) {
        if (Project *p = m_solution->startup(); p && !p->sourceFiles().isEmpty())
            m_docs->openFile(p->sourceFiles().first());
    }
}

void MainWindow::saveLayout()
{
    QSettings &raw = Settings::instance().raw();
    raw.setValue(QStringLiteral("window/geometry"), saveGeometry());
    raw.setValue(m_debugLayout ? QStringLiteral("window/debugState") : QStringLiteral("window/state"), saveState());
}

void MainWindow::closeEvent(QCloseEvent *e)
{
    if (m_debugger->isActive()) {
        if (QMessageBox::question(this, QStringLiteral("Visual Studio Linux"), tr("Do you want to stop debugging?")) != QMessageBox::Yes) {
            e->ignore();
            return;
        }
        m_debugger->stop();
    }
    if (m_build->isBusy())
        m_build->cancel();
    saveSession();
    if (!m_docs->confirmCloseAll()) {
        e->ignore();
        return;
    }
    if (m_debugLayout)
        switchLayout(false);
    saveLayout();
    Settings::instance().raw().setValue(QStringLiteral("debug/breakpoints"), BreakpointStore::instance().serialize());
    if (m_analysisRun)
        Settings::set(QStringLiteral("build/extraFlags"), m_savedExtraFlags);
    e->accept();
}

// ------------------------------------------------------------------ projects

Project *MainWindow::currentProject() const
{
    if (!m_solution)
        return nullptr;
    if (Project *p = m_solution->project(m_selectedProject))
        return p;
    if (Project *p = m_solution->projectForFile(currentFile()))
        return p;
    return m_solution->startup();
}

QString MainWindow::currentFile() const
{
    EditorView *v = m_docs->currentView();
    return v ? v->filePath() : QString();
}

QVector<Project *> MainWindow::projectsFor(const QString &scope) const
{
    if (scope == u"project")
        if (Project *p = currentProject())
            return {p};
    // F5 builds the startup project and (through buildOrder) its dependencies.
    if (scope == u"startup" && m_solution)
        if (Project *p = m_solution->startup())
            return {p};
    return {};
}

void MainWindow::newProject()
{
    NewProjectDialog dlg(this);
    if (dlg.exec() == QDialog::Accepted && !dlg.createdPath().isEmpty())
        openPath(dlg.createdPath());
}

void MainWindow::cloneRepository()
{
    const QString p = StartWindow::runCloneDialog(this);
    if (!p.isEmpty())
        openPath(p);
}

void MainWindow::addNewProjectToSolution()
{
    if (!m_solution || m_solution->folderMode) {
        newProject();
        return;
    }
    NewProjectDialog dlg(this, m_solution->directory());
    if (dlg.exec() != QDialog::Accepted)
        return;
    auto p = std::make_unique<Project>();
    QString err;
    if (!p->load(dlg.createdPath(), &err)) {
        QMessageBox::warning(this, QStringLiteral("Visual Studio Linux"), err);
        return;
    }
    const QString first = p->sourceFiles().value(0);
    m_solution->addProject(std::move(p));
    if (!m_solution->save(&err))
        QMessageBox::warning(this, QStringLiteral("Visual Studio Linux"), err);
    m_solution->notifyChanged();
    if (!first.isEmpty())
        openFile(first);
}

void MainWindow::addExistingProjectToSolution()
{
    if (!m_solution || m_solution->folderMode)
        return;
    const QString path = QFileDialog::getOpenFileName(this, tr("Add Existing Project"), m_solution->directory(),
                                                      tr("Visual Studio Linux Projects (*.nproj)"));
    if (path.isEmpty())
        return;
    auto p = std::make_unique<Project>();
    QString err;
    if (!p->load(path, &err)) {
        QMessageBox::warning(this, QStringLiteral("Visual Studio Linux"), err);
        return;
    }
    if (m_solution->project(p->name)) {
        QMessageBox::warning(this, QStringLiteral("Visual Studio Linux"), tr("A project named '%1' is already in the solution.").arg(p->name));
        return;
    }
    m_solution->addProject(std::move(p));
    m_solution->save(&err);
    m_solution->notifyChanged();
}

void MainWindow::addNewItem(Project *p, const QString &dir)
{
    if (!p) {
        QMessageBox::information(this, QStringLiteral("Visual Studio Linux"), tr("Open or create a project first."));
        return;
    }
    AddNewItemDialog dlg(p->name, dir.isEmpty() ? p->directory() : dir, this);
    if (dlg.exec() != QDialog::Accepted)
        return;
    const QStringList created = dlg.createdFiles();
    if (!m_solution->folderMode) {
        for (const QString &f : created)
            if (!p->containsFile(f))
                p->files.append({p->relativePath(f), Project::filterForFile(f)});
        QString err;
        if (!p->save(&err))
            QMessageBox::warning(this, QStringLiteral("Visual Studio Linux"), err);
    }
    m_solution->notifyChanged();
    // Open the header last for a class so the .cpp... VS opens both; keep the
    // first created file active.
    for (int i = created.size() - 1; i >= 0; --i)
        openFile(created[i]);
}

void MainWindow::addExistingItem(Project *p)
{
    if (!p || m_solution->folderMode)
        return;
    const QStringList files = QFileDialog::getOpenFileNames(this, tr("Add Existing Item - %1").arg(p->name), p->directory(),
                                                            tr("C/C++ Files (*.c *.cc *.cpp *.cxx *.h *.hh *.hpp *.inl);;All Files (*)"));
    if (files.isEmpty())
        return;
    for (const QString &f : files)
        if (!p->containsFile(f))
            p->files.append({p->relativePath(f), Project::filterForFile(f)});
    QString err;
    if (!p->save(&err))
        QMessageBox::warning(this, QStringLiteral("Visual Studio Linux"), err);
    m_solution->notifyChanged();
}

void MainWindow::showProjectProperties(Project *p)
{
    if (!p) {
        QMessageBox::information(this, QStringLiteral("Visual Studio Linux"), tr("Select a project in Solution Explorer first."));
        return;
    }
    if (m_solution && m_solution->folderMode) {
        QMessageBox::information(this, QStringLiteral("Visual Studio Linux"),
                                 tr("Folder views have no project file. Create a project to configure build settings."));
        return;
    }
    ProjectPropertiesDialog dlg(p, m_solution.get(), m_config, m_platform, this);
    dlg.exec();
    onExplorerSelection(m_selKind, m_selectedProject, m_selPath);
}

void MainWindow::onExplorerAction(const QString &action, const QString &project, const QString &path)
{
    Project *p = m_solution ? m_solution->project(project) : nullptr;
    if (action == u"build" && p)
        runBuild(BuildManager::Action::Build, {p});
    else if (action == u"rebuild" && p)
        runBuild(BuildManager::Action::Rebuild, {p});
    else if (action == u"clean" && p)
        runBuild(BuildManager::Action::Clean, {p});
    else if (action == u"buildSolution")
        buildFor(BuildManager::Action::Build, QStringLiteral("solution"));
    else if (action == u"rebuildSolution")
        buildFor(BuildManager::Action::Rebuild, QStringLiteral("solution"));
    else if (action == u"cleanSolution")
        buildFor(BuildManager::Action::Clean, QStringLiteral("solution"));
    else if (action == u"addNewItem")
        addNewItem(p ? p : currentProject(), QFileInfo(path).isDir() ? path : QString());
    else if (action == u"addExistingItem")
        addExistingItem(p ? p : currentProject());
    else if (action == u"setStartup" && p && m_solution) {
        m_solution->startupProject = p->name;
        m_solution->save();
        m_solution->notifyChanged();
    } else if (action == u"removeProject" && p && m_solution) {
        if (QMessageBox::question(this, QStringLiteral("Visual Studio Linux"),
                                  tr("'%1' will be removed from the solution. The project files stay on disk.").arg(p->name),
                                  QMessageBox::Ok | QMessageBox::Cancel)
            != QMessageBox::Ok)
            return;
        m_solution->removeProject(p->name);
        m_selectedProject.clear();
        m_solution->save();
        m_solution->notifyChanged();
    } else if (action == u"projectProperties")
        showProjectProperties(p ? p : currentProject());
    else if (action == u"newProject")
        addNewProjectToSolution();
    else if (action == u"existingProject")
        addExistingProjectToSolution();
    else if (action == u"openTerminal") {
        const QFileInfo fi(path);
        m_terminal->setWorkingDirectory(fi.isDir() ? path : (p ? p->directory() : fi.absolutePath()));
        showDock(m_docks.value(QStringLiteral("terminal")));
    } else if (action == u"compileFile") {
        if (openFile(path))
            compileCurrentFile();
    }
}

void MainWindow::onExplorerSelection(int kind, const QString &project, const QString &path)
{
    if (kind != 0) {
        m_selKind = kind;
        m_selectedProject = project;
        m_selPath = path;
    }
    if (!m_solution) {
        m_properties->clearProperties();
        return;
    }
    Project *p = m_solution->project(m_selectedProject);
    switch (m_selKind) {
    case SolutionExplorer::KindProject:
        if (p)
            m_properties->showProject(p, m_solution->directory(), m_config, m_platform);
        break;
    case SolutionExplorer::KindFile:
        m_properties->showFile(m_selPath, p);
        break;
    default:
        m_properties->showSolution(m_solution.get());
        break;
    }
}

// ------------------------------------------------------------------ build

QStringList MainWindow::flagsFor(const QString &file) const
{
    const bool isC = file.endsWith(QStringLiteral(".c"));
    if (Project *p = m_solution ? m_solution->projectForFile(file) : nullptr) {
        QStringList out{BuildManager::compilerFor(*p, file)};
        out << BuildManager::compileFlags(*p, m_config, m_platform, m_solution->directory(), isC);
        return out;
    }
    auto loose = BuildManager::makeLooseProject(file);
    QStringList out{BuildManager::compilerFor(*loose, file)};
    out << BuildManager::compileFlags(*loose, m_config, m_platform, loose->directory(), isC);
    return out;
}

void MainWindow::runBuild(BuildManager::Action action, const QVector<Project *> &projects, std::function<void(bool)> then,
                          std::shared_ptr<Project> loose)
{
    if (m_build->isBusy() || m_debugger->isActive())
        return;
    if (Settings::flag(QStringLiteral("editor/autoSaveOnBuild")))
        m_docs->saveAll();

    BuildManager::Request req;
    req.configuration = m_config;
    req.platform = m_platform;
    req.action = action;
    if (loose) {
        m_looseProject = loose;
        req.looseProject = loose;
    } else if (m_solution && !m_solution->projects().empty()) {
        req.solution = m_solution.get();
        req.projects = projects;
    } else {
        const QString file = currentFile();
        if (file.isEmpty() || !Project::isCompilable(file)) {
            QMessageBox::information(this, QStringLiteral("Visual Studio Linux"),
                                     tr("There is nothing to build. Open a solution, or a C/C++ source file."));
            return;
        }
        m_looseProject = BuildManager::makeLooseProject(file);
        req.looseProject = m_looseProject;
    }

    connectOnce(m_build, &BuildManager::finished, this, [this, then](const BuildManager::Summary &s) {
        m_buildProgress->hide();
        for (EditorView *v : m_docs->views())
            v->setBuildDiagnostics(m_errors->buildDiagnosticsFor(v->filePath()));
        if (s.cancelled)
            setStatus(tr("Build cancelled"));
        else
            setStatus(s.ok() ? tr("Build succeeded") : tr("Build failed"));
        if (!s.ok() && s.errors > 0 && !then)
            showDock(m_docks.value(QStringLiteral("errors")));
        updateActions();
        if (then)
            then(s.ok());
    });
    m_build->start(req);
}

void MainWindow::buildFor(BuildManager::Action action, const QString &scope)
{
    runBuild(action, projectsFor(scope));
}

void MainWindow::compileCurrentFile()
{
    EditorView *v = m_docs->currentView();
    if (!v || v->isUntitled() || !Project::isCompilable(v->filePath()) || m_build->isBusy())
        return;
    m_docs->saveView(v);
    const QString file = v->filePath();
    QStringList flags = flagsFor(file);
    const QString compiler = flags.takeFirst();
    flags << QStringLiteral("-c") << file << QStringLiteral("-o") << QStringLiteral("/dev/null");
    m_output->clear(QStringLiteral("Build"));
    m_output->show(QStringLiteral("Build"));
    showDock(m_docks.value(QStringLiteral("output")));
    m_errors->clearBuild();
    m_output->append(QStringLiteral("Build"), tr("1>------ Build started: File: %1 ------").arg(QFileInfo(file).fileName()));
    m_output->append(QStringLiteral("Build"), QStringLiteral("1>") + QFileInfo(file).fileName());
    setStatus(tr("Compiling %1...").arg(QFileInfo(file).fileName()));
    auto *proc = new QProcess(this);
    proc->setProcessChannelMode(QProcess::MergedChannels);
    proc->setWorkingDirectory(QFileInfo(file).absolutePath());
    connect(proc, &QProcess::finished, this, [this, proc, file](int code) {
        const QString out = DiagnosticParser::stripAnsi(QString::fromLocal8Bit(proc->readAll()));
        int errors = 0;
        for (const QString &line : out.split(u'\n', Qt::SkipEmptyParts)) {
            m_output->append(QStringLiteral("Build"), QStringLiteral("1>") + line);
            if (auto d = DiagnosticParser::parseLine(line, QFileInfo(file).absolutePath())) {
                errors += d->severity == Diagnostic::Severity::Error;
                m_errors->addBuild(*d);
            }
        }
        if (EditorView *v = m_docs->viewFor(file))
            v->setBuildDiagnostics(m_errors->buildDiagnosticsFor(file));
        m_output->append(QStringLiteral("Build"),
                         tr("========== Compile: %1 succeeded, %2 failed ==========").arg(code == 0).arg(code != 0));
        setStatus(code == 0 ? tr("Compile succeeded") : tr("Compile failed"));
        if (errors)
            showDock(m_docks.value(QStringLiteral("errors")));
        proc->deleteLater();
    });
    proc->start(compiler, flags);
}

void MainWindow::runCodeAnalysis()
{
    if (m_build->isBusy())
        return;
    // GCC's static analyzer runs as part of compilation; rebuild with it on.
    m_savedExtraFlags = Settings::str(QStringLiteral("build/extraFlags"));
    m_analysisRun = true;
    Settings::set(QStringLiteral("build/extraFlags"), QString(m_savedExtraFlags + QStringLiteral(" -fanalyzer")).trimmed());
    runBuild(BuildManager::Action::Rebuild, {}, [this](bool) {
        Settings::set(QStringLiteral("build/extraFlags"), m_savedExtraFlags);
        m_analysisRun = false;
        m_output->append(QStringLiteral("Build"), tr("Code analysis (-fanalyzer) completed."));
        showDock(m_docks.value(QStringLiteral("errors")));
    });
    if (!m_build->isBusy()) { // nothing to build
        Settings::set(QStringLiteral("build/extraFlags"), m_savedExtraFlags);
        m_analysisRun = false;
    }
}

bool MainWindow::launchTarget(QString *program, QString *args, QString *workDir, QString *why)
{
    Project *p = nullptr;
    QString solDir;
    if (m_solution && !m_solution->projects().empty()) {
        p = m_solution->startup();
        solDir = m_solution->directory();
        if (!p) {
            *why = tr("There is no startup project. Right-click a project in Solution Explorer and choose "
                      "'Set as Startup Project'.");
            return false;
        }
    } else if (m_looseProject) {
        p = m_looseProject.get();
        solDir = p->directory();
    } else {
        *why = tr("There is nothing to start. Open a solution or a C/C++ source file.");
        return false;
    }
    if (p->type != Project::Type::Application) {
        *why = tr("Unable to start program '%1'.\n\nA project with an output type of library cannot be started directly. "
                  "Add an executable project that references the library and set it as the startup project.")
                   .arg(p->targetPath(solDir, m_config, m_platform));
        return false;
    }
    *program = p->targetPath(solDir, m_config, m_platform);
    *args = p->expand(p->debugArguments, solDir, m_config, m_platform);
    *workDir = p->expand(p->workingDirectory, solDir, m_config, m_platform);
    if (workDir->isEmpty() || !QFileInfo(*workDir).isDir())
        *workDir = p->directory();
    if (!QFileInfo::exists(*program)) {
        *why = tr("Unable to start program '%1'.\n\nThe system cannot find the file specified.").arg(*program);
        return false;
    }
    return true;
}

void MainWindow::startDebugging()
{
    if (m_debugger->state() == Debugger::State::Paused) {
        m_debugger->continueExecution();
        return;
    }
    if (m_debugger->isActive() || m_build->isBusy())
        return;
    const bool breakAtMain = std::exchange(m_breakOnEntryOnce, false);
    runBuild(BuildManager::Action::Build, projectsFor(m_solution ? QStringLiteral("startup") : QString()),
             [this, breakAtMain](bool ok) {
                 if (!ok) {
                     const auto r = QMessageBox::question(
                         this, QStringLiteral("Visual Studio Linux"),
                         tr("There were build errors. Would you like to continue and run the last successful build?"));
                     if (r != QMessageBox::Yes) {
                         showDock(m_docks.value(QStringLiteral("errors")));
                         return;
                     }
                 }
                 QString program, args, wd, why;
                 if (!launchTarget(&program, &args, &wd, &why)) {
                     QMessageBox::critical(this, QStringLiteral("Visual Studio Linux"), why);
                     return;
                 }
                 m_debugProgram = program;
                 m_output->clear(QStringLiteral("Debug"));
                 m_output->show(QStringLiteral("Debug"));
                 m_debugger->start(program, args, wd, breakAtMain);
             });
}

void MainWindow::startWithoutDebugging()
{
    if (m_debugger->isActive() || m_build->isBusy())
        return;
    runBuild(BuildManager::Action::Build, {}, [this](bool ok) {
        if (!ok) {
            const auto r = QMessageBox::question(
                this, QStringLiteral("Visual Studio Linux"),
                tr("There were build errors. Would you like to continue and run the last successful build?"));
            if (r != QMessageBox::Yes)
                return;
        }
        QString program, args, wd, why;
        if (!launchTarget(&program, &args, &wd, &why)) {
            QMessageBox::critical(this, QStringLiteral("Visual Studio Linux"), why);
            return;
        }
        m_runner->run(program, args, wd);
    });
}

void MainWindow::quickRun(bool debug)
{
    if (m_debugger->isActive() || m_build->isBusy())
        return;
    EditorView *v = m_docs->currentView();
    if (!v) {
        QMessageBox::information(this, QStringLiteral("Visual Studio Linux"),
                                 tr("Quick Run compiles and runs the C or C++ file you are editing.\n\n"
                                    "Open or create a source file first (File > Open > File...)."));
        return;
    }
    if (v->isUntitled() && !m_docs->saveViewAs(v))
        return;
    const QString file = v->filePath();
    if (!Project::isCompilable(file)) {
        QMessageBox::information(this, QStringLiteral("Visual Studio Linux"),
                                 tr("Quick Run works on C and C++ source files (.c, .cpp, .cc, .cxx).\n\n'%1' is not one.")
                                     .arg(QFileInfo(file).fileName()));
        return;
    }
    if (!m_docs->saveView(v))
        return;
    // Same incremental engine as a project build, on a throw-away one-file
    // project; objects go to the cache, the executable next to the source.
    auto project = BuildManager::makeLooseProject(file);
    runBuild(
        BuildManager::Action::Build, {},
        [this, project, file, debug](bool ok) {
            if (!ok) {
                setStatus(tr("Quick Run: build failed"));
                showDock(m_docks.value(QStringLiteral("errors")));
                return;
            }
            const QString program = project->targetPath(project->directory(), m_config, m_platform);
            if (!QFileInfo::exists(program)) {
                QMessageBox::critical(this, QStringLiteral("Visual Studio Linux"),
                                      tr("Unable to start program '%1'.\n\nThe file was not produced by the build.").arg(program));
                return;
            }
            const QString wd = QFileInfo(file).absolutePath();
            if (debug) {
                m_debugProgram = program;
                m_output->clear(QStringLiteral("Debug"));
                m_output->show(QStringLiteral("Debug"));
                m_debugger->start(program, {}, wd, false);
            } else {
                setStatus(tr("Quick Run: %1").arg(QFileInfo(program).fileName()), 4000);
                m_runner->run(program, {}, wd);
            }
        },
        project);
}

void MainWindow::debugToLine(const QString &file, int line)
{
    if (!BreakpointStore::instance().has(file, line))
        BreakpointStore::instance().add(file, line);
    startDebugging();
}

void MainWindow::stopDebugging()
{
    if (m_debugger->isActive())
        m_debugger->stop();
}

void MainWindow::restartDebugging()
{
    if (!m_debugger->isActive()) {
        startDebugging();
        return;
    }
    connectOnce(m_debugger, &Debugger::stateChanged, this, [this](Debugger::State) {
        QTimer::singleShot(0, this, &MainWindow::startDebugging);
    });
    // stateChanged fires for every transition; only NotRunning matters, and
    // stop() moves straight there.
    m_debugger->stop();
}

void MainWindow::onDebuggerState(Debugger::State s)
{
    const bool active = s != Debugger::State::NotRunning;
    m_debugBar->setVisible(active);
    switchLayout(active);
    QAction *start = a(QStringLiteral("debug.start"));
    start->setText(active ? tr("&Continue") : tr("&Start Debugging"));
    IconProvider::bind(start, active ? QStringLiteral("continue") : QStringLiteral("start"));
    IconProvider::bind(m_startButton, active ? QStringLiteral("continue") : QStringLiteral("start"));
    m_startButton->setText(active ? tr("Continue") : tr("Local GDB Debugger"));
    switch (s) {
    case Debugger::State::Starting:
        setStatus(tr("Starting debugger..."));
        break;
    case Debugger::State::Running:
        setStatus(tr("Running"));
        if (m_debugView)
            m_debugView->editor()->setDebugLine(0);
        break;
    case Debugger::State::Paused:
        setStatus(tr("Ready"));
        break;
    case Debugger::State::NotRunning:
        setStatus(tr("Ready"));
        if (m_debugView)
            m_debugView->editor()->setDebugLine(0);
        m_debugView.clear();
        m_locals->setVariables({});
        m_autos->setVariables({});
        m_autos->setAutoNames({});
        m_callStack->setFrames({}, 0, {});
        break;
    }
    updateTitle();
    updateActions();
}

void MainWindow::onDebugLocation(const QString &file, int line)
{
    if (m_debugView)
        m_debugView->editor()->setDebugLine(0);
    m_debugView.clear();
    if (file.isEmpty() || !QFileInfo::exists(file))
        return;
    EditorView *v = openFile(file, line, 1);
    if (!v)
        return;
    v->editor()->setDebugLine(line);
    m_debugView = v;
    // Autos: identifiers on the current and the previous line.
    {
        static const QRegularExpression ident(QStringLiteral("\\b[A-Za-z_]\\w*\\b"));
        QSet<QString> names;
        const QTextDocument *doc = v->editor()->document();
        for (int n : {line - 2, line - 1}) {
            const QTextBlock b = doc->findBlockByNumber(n);
            if (!b.isValid())
                continue;
            for (auto it = ident.globalMatch(b.text()); it.hasNext();)
                names.insert(it.next().captured());
        }
        m_autos->setAutoNames(names);
    }
    v->editor()->setFocus();
    raise();
    activateWindow();
}

void MainWindow::switchLayout(bool debugMode)
{
    if (debugMode == m_debugLayout)
        return;
    QSettings &raw = Settings::instance().raw();
    raw.setValue(m_debugLayout ? QStringLiteral("window/debugState") : QStringLiteral("window/state"), saveState());
    m_debugLayout = debugMode;
    const QByteArray state = raw.value(debugMode ? QStringLiteral("window/debugState") : QStringLiteral("window/state")).toByteArray();
    if (!state.isEmpty() && restoreState(state)) {
        m_debugBar->setVisible(debugMode);
        return;
    }
    // First time: derive the layout like VS does. Debugging puts Locals and
    // Watch bottom-left, Call Stack / Breakpoints / Output bottom-right.
    auto d = [this](const char *id) { return m_docks.value(QString::fromLatin1(id)); };
    if (debugMode) {
        for (const char *id : {"autos", "locals", "watch", "callstack", "breakpoints", "output", "errors"}) {
            d(id)->setFloating(false);
            removeDockWidget(d(id));
        }
        addDockWidget(Qt::BottomDockWidgetArea, d("autos"));
        splitDockWidget(d("autos"), d("callstack"), Qt::Horizontal);
        tabifyDockWidget(d("autos"), d("locals"));
        tabifyDockWidget(d("locals"), d("watch"));
        for (const char *id : {"breakpoints", "errors", "output"})
            tabifyDockWidget(d("callstack"), d(id));
        for (const char *id : {"autos", "locals", "watch", "callstack", "breakpoints", "output", "errors"})
            d(id)->show();
        for (const char *id : {"tasks", "find", "terminal"})
            d(id)->hide();
        d("autos")->raise();
        d("callstack")->raise();
        resizeDocks({d("autos"), d("callstack")}, {width() / 2, width() / 2}, Qt::Horizontal);
    } else {
        for (const char *id : {"autos", "locals", "watch", "callstack", "breakpoints"})
            d(id)->hide();
    }
    m_debugBar->setVisible(debugMode);
}

void MainWindow::updateActions()
{
    const bool debugging = m_debugger->isActive();
    const bool paused = m_debugger->state() == Debugger::State::Paused;
    const bool running = m_debugger->state() == Debugger::State::Running;
    const bool building = m_build->isBusy();
    const bool hasEditor = m_docs->currentView() != nullptr;
    for (QAction *x : std::as_const(m_debugOnly))
        x->setEnabled(debugging);
    for (QAction *x : std::as_const(m_notDebugging))
        x->setEnabled(!debugging && !building);
    for (QAction *x : std::as_const(m_needsEditor))
        x->setEnabled(hasEditor);
    for (QAction *x : std::as_const(m_needsSolution))
        x->setEnabled(m_solution != nullptr);
    a(QStringLiteral("build.cancel"))->setEnabled(building);
    a(QStringLiteral("debug.start"))->setEnabled(!building && (!debugging || paused));
    a(QStringLiteral("debug.stepInto"))->setEnabled(!building && (!debugging || paused));
    a(QStringLiteral("debug.stepOver"))->setEnabled(!building && (!debugging || paused));
    a(QStringLiteral("debug.stepOut"))->setEnabled(paused);
    a(QStringLiteral("debug.runToCursor"))->setEnabled(paused && hasEditor);
    a(QStringLiteral("debug.showNext"))->setEnabled(paused);
    a(QStringLiteral("debug.pause"))->setEnabled(running);
    a(QStringLiteral("debug.addWatch"))->setEnabled(hasEditor);
    a(QStringLiteral("file.closeSolution"))->setEnabled(m_solution != nullptr);
    // VS colours the status bar: purple with no solution, blue with one,
    // orange while debugging.
    setStatusMode(debugging ? QStringLiteral("debug") : m_solution ? QStringLiteral("normal") : QStringLiteral("idle"));
    m_configBox->setEnabled(!debugging && !building);
    m_platformBox->setEnabled(!debugging && !building);
}

void MainWindow::setStatus(const QString &text, int timeoutMs)
{
    m_statusText->setText(text);
    if (timeoutMs > 0)
        QTimer::singleShot(timeoutMs, this, [this, text] {
            if (m_statusText->text() == text)
                m_statusText->setText(tr("Ready"));
        });
}

void MainWindow::setStatusMode(const QString &mode)
{
    QStatusBar *sb = statusBar();
    if (sb->property("mode").toString() == mode)
        return;
    sb->setProperty("mode", mode);
    sb->style()->unpolish(sb);
    sb->style()->polish(sb);
    for (QWidget *w : sb->findChildren<QWidget *>()) {
        w->style()->unpolish(w);
        w->style()->polish(w);
    }
}

// ------------------------------------------------------------------ editors

void MainWindow::onViewOpened(EditorView *v)
{
    if (m_solution)
        if (Project *p = m_solution->projectForFile(v->filePath()))
            v->setProjectName(p->name);
    v->setBuildDiagnostics(m_errors->buildDiagnosticsFor(v->filePath()));
    connect(v, &EditorView::liveDiagnosticsChanged, this, [this, v](QVector<Diagnostic> d) {
        if (Project *p = m_solution ? m_solution->projectForFile(v->filePath()) : nullptr)
            for (Diagnostic &x : d)
                x.project = p->name;
        m_errors->setLive(v->filePath(), d);
    });
    connect(v, &EditorView::showErrorListRequested, this, [this] { showDock(m_docks.value(QStringLiteral("errors"))); });
    connect(v, &EditorView::modificationChanged, this, [this] { updateTitle(); });
    CodeEditor *ed = v->editor();
    connect(ed, &CodeEditor::hoverEvaluate, this, [this](const QString &expr, const QPoint &pos) {
        if (m_debugger->state() != Debugger::State::Paused || expr.isEmpty())
            return;
        QPointer<MainWindow> self(this);
        m_debugger->evaluate(expr, [self, expr, pos](bool ok, const QString &value) {
            if (self && ok)
                QToolTip::showText(pos, QStringLiteral("<b>%1</b> = %2").arg(expr.toHtmlEscaped(), value.toHtmlEscaped()));
        });
    });
    connect(ed, &CodeEditor::runToCursorRequested, this, [this, v](int line) {
        if (m_debugger->state() == Debugger::State::Paused)
            m_debugger->runToCursor(v->filePath(), line);
    });
    connect(ed, &CodeEditor::contextMenuAboutToShow, this, [this, ed](QMenu *menu) {
        const bool paused = m_debugger->state() == Debugger::State::Paused;
        if (!m_debugger->isActive() && Project::isCompilable(ed->filePath())) {
            menu->addAction(a(QStringLiteral("debug.quickRun")));
            menu->addAction(a(QStringLiteral("debug.quickDebug")));
            menu->addSeparator();
        }
        QAction *undo = menu->addAction(IconProvider::icon(QStringLiteral("undo")), tr("Undo"), ed, &CodeEditor::undo);
        undo->setEnabled(ed->document()->isUndoAvailable());
        menu->addSeparator();
        for (const char *id : {"edit.cut", "edit.copy", "edit.paste"})
            menu->addAction(a(QString::fromLatin1(id)));
        menu->addSeparator();
        QMenu *snip = menu->addMenu(tr("Snippet"));
        snip->addAction(a(QStringLiteral("edit.completeWord")));
        menu->addAction(a(QStringLiteral("edit.goToLine")));
        menu->addSeparator();
        QMenu *bp = menu->addMenu(IconProvider::icon(QStringLiteral("breakpoint")), tr("Breakpoint"));
        bp->addAction(a(QStringLiteral("debug.toggleBreakpoint")));
        bp->addAction(a(QStringLiteral("debug.deleteAllBreakpoints")));
        if (paused) {
            menu->addAction(a(QStringLiteral("debug.runToCursor")));
            menu->addAction(a(QStringLiteral("debug.addWatch")));
        }
        menu->addSeparator();
        QMenu *outl = menu->addMenu(tr("Outlining"));
        for (const char *id : {"edit.toggleOutlining", "edit.collapseAll", "edit.expandAll"})
            outl->addAction(a(QString::fromLatin1(id)));
        menu->addAction(a(QStringLiteral("edit.formatDocument")));
        menu->addAction(a(QStringLiteral("edit.toggleComment")));
        menu->addSeparator();
        menu->addAction(a(QStringLiteral("build.compile")));
        menu->addAction(a(QStringLiteral("edit.findInFiles")));
    });
    rebuildWindowMenu();
    updateActions();
}

void MainWindow::onCurrentViewChanged(EditorView *v)
{
    const QString path = v ? v->filePath() : QString();
    m_errors->setCurrentFile(path);
    if (v && !v->isUntitled() && m_solution)
        m_explorer->selectFile(path);
    updateTitle();
    updateActions();
}

void MainWindow::navigateTo(const QString &file, int line, int column)
{
    if (file.isEmpty())
        return;
    if (EditorView *v = openFile(file, line, qMax(1, column)))
        v->editor()->setFocus();
}

void MainWindow::goToLine()
{
    EditorView *v = m_docs->currentView();
    if (!v)
        return;
    CodeEditor *e = v->editor();
    bool ok = false;
    const int max = e->document()->blockCount();
    const int line = QInputDialog::getInt(this, tr("Go To Line"), tr("Line number (1 - %1):").arg(max), e->currentLine(), 1,
                                          max, 1, &ok);
    if (ok) {
        m_docs->recordPosition();
        e->goToLine(line);
        e->setFocus();
    }
}

void MainWindow::findInFiles()
{
    QString initial;
    if (EditorView *v = m_docs->currentView()) {
        initial = v->editor()->textCursor().selectedText();
        if (initial.isEmpty() || initial.contains(QChar::ParagraphSeparator))
            initial = v->editor()->wordUnderCursor();
    }
    FindInFilesDialog dlg(initial, this);
    if (dlg.exec() != QDialog::Accepted)
        return;
    QStringList files;
    QString label;
    switch (dlg.scope()) {
    case FindInFilesDialog::Scope::Solution:
        if (m_solution)
            for (const auto &p : m_solution->projects())
                files << allProjectFiles(*p);
        label = tr("Entire solution");
        break;
    case FindInFilesDialog::Scope::CurrentProject:
        if (Project *p = currentProject())
            files = allProjectFiles(*p);
        label = tr("Current project");
        break;
    case FindInFilesDialog::Scope::CurrentDocument:
        if (!currentFile().isEmpty())
            files << currentFile();
        label = tr("Current document");
        break;
    case FindInFilesDialog::Scope::OpenDocuments:
        for (EditorView *v : m_docs->views())
            if (!v->isUntitled())
                files << v->filePath();
        label = tr("All open documents");
        break;
    case FindInFilesDialog::Scope::Folder: {
        QDirIterator it(dlg.folder(), dlg.fileTypes(), QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString f = it.next();
            if (!f.contains(QStringLiteral("/.git/")) && !f.contains(QStringLiteral("/obj/")))
                files << f;
        }
        label = dlg.folder();
        break;
    }
    }
    // Apply the file type filter to project-based scopes too.
    if (dlg.scope() != FindInFilesDialog::Scope::Folder && dlg.scope() != FindInFilesDialog::Scope::CurrentDocument) {
        const QStringList types = dlg.fileTypes();
        QStringList filtered;
        for (const QString &f : std::as_const(files))
            if (types.isEmpty() || QDir::match(types, QFileInfo(f).fileName()))
                filtered << f;
        files = filtered;
    }
    files.removeDuplicates();
    m_find->start(dlg.query(), files, label);
    showDock(m_docks.value(QStringLiteral("find")));
}

void MainWindow::showOptions(const QString &page)
{
    OptionsDialog dlg(this, page);
    dlg.exec();
}

void MainWindow::openCommandSearch()
{
    QLineEdit *box = m_titleBar->searchBox();
    m_commandSearch->popup(box->mapToGlobal(QPoint(0, 0)), box->width() + 160);
}

void MainWindow::showShortcuts()
{
    QDialog dlg(this);
    dlg.setWindowTitle(tr("Keyboard Shortcuts"));
    dlg.resize(620, 560);
    auto *v = new QVBoxLayout(&dlg);
    auto *filter = new QLineEdit(&dlg);
    filter->setPlaceholderText(tr("Search commands or keys"));
    filter->setClearButtonEnabled(true);
    v->addWidget(filter);
    auto *tree = new QTreeWidget(&dlg);
    tree->setHeaderLabels({tr("Command"), tr("Shortcut")});
    tree->setRootIsDecorated(false);
    tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (QAction *x : std::as_const(m_actions)) {
        if (x->shortcut().isEmpty())
            continue;
        auto *it = new QTreeWidgetItem(tree, {x->text().remove(u'&'), x->shortcut().toString(QKeySequence::NativeText)});
        it->setIcon(0, x->icon());
    }
    tree->sortItems(0, Qt::AscendingOrder);
    v->addWidget(tree, 1);
    connect(filter, &QLineEdit::textChanged, &dlg, [tree](const QString &t) {
        for (int i = 0; i < tree->topLevelItemCount(); ++i) {
            QTreeWidgetItem *it = tree->topLevelItem(i);
            it->setHidden(!t.isEmpty() && !it->text(0).contains(t, Qt::CaseInsensitive)
                          && !it->text(1).contains(t, Qt::CaseInsensitive));
        }
    });
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dlg);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    v->addWidget(buttons);
    dlg.exec();
}

// ------------------------------------------------------------------ updates

void MainWindow::setupUpdater()
{
    m_updater = new Updater(this);
    connect(m_updater, &Updater::output, this, [this](const QString &t) { m_output->append(QStringLiteral("Updates"), t); });
    connect(m_updater, &Updater::stateChanged, this, &MainWindow::onUpdaterState);
    connect(m_updateButton, &QToolButton::clicked, this, [this] {
        switch (m_updater->state()) {
        case Updater::State::Ready:
            restartForUpdate();
            break;
        case Updater::State::Available:
            m_updater->install();
            break;
        default:
            m_output->show(QStringLiteral("Updates"));
            showDock(m_docks.value(QStringLiteral("output")));
            break;
        }
    });

    // The bell holds notifications, like VS: here, the update status.
    auto *menu = new QMenu(m_bell);
    connect(menu, &QMenu::aboutToShow, this, [this, menu] {
        menu->clear();
        menu->addAction(m_updater->statusText())->setEnabled(false);
        menu->addSeparator();
        const Updater::State s = m_updater->state();
        if (s == Updater::State::Ready)
            menu->addAction(tr("Restart to Update"), this, &MainWindow::restartForUpdate);
        if (s == Updater::State::Available || s == Updater::State::Failed)
            menu->addAction(tr("Install Update"), m_updater, &Updater::install);
        menu->addAction(a(QStringLiteral("help.checkUpdates")));
        menu->addAction(tr("Show Update Log"), this, [this] {
            m_output->show(QStringLiteral("Updates"));
            showDock(m_docks.value(QStringLiteral("output")));
        });
        menu->addAction(tr("What's New"), this, [] {
            QDesktopServices::openUrl(QUrl(QStringLiteral("https://github.com/mf9z/vslinux/commits/main")));
        });
    });
    m_bell->setMenu(menu);
    m_bell->setPopupMode(QToolButton::InstantPopup);
    m_bell->setStyleSheet(QStringLiteral("QToolButton::menu-indicator { image: none; }"));

    if (!Updater::builtIn())
        return;
    auto autoCheck = [this] {
        if (Settings::flag(QStringLiteral("env/checkUpdates")))
            m_updater->check(Settings::flag(QStringLiteral("env/autoInstallUpdates")));
    };
    QTimer::singleShot(8000, this, autoCheck); // after startup has settled
    auto *timer = new QTimer(this);
    timer->setInterval(4 * 60 * 60 * 1000);
    connect(timer, &QTimer::timeout, this, autoCheck);
    timer->start();
}

void MainWindow::checkForUpdates()
{
    switch (m_updater->state()) {
    case Updater::State::Disabled:
        QMessageBox::information(this, QStringLiteral("Visual Studio Linux"),
                                 tr("This copy was built from source without the updater, so it can't update itself.\n\n"
                                    "Install it with scripts/install.sh to get automatic updates."));
        return;
    case Updater::State::Ready:
        if (QMessageBox::question(this, QStringLiteral("Visual Studio Linux"), m_updater->statusText() + u'\n' + tr("Restart now?"))
            == QMessageBox::Yes)
            restartForUpdate();
        return;
    case Updater::State::Installing:
        m_output->show(QStringLiteral("Updates"));
        showDock(m_docks.value(QStringLiteral("output")));
        return;
    default:
        break;
    }
    m_manualUpdateCheck = true;
    m_updater->check(Settings::flag(QStringLiteral("env/autoInstallUpdates")));
}

void MainWindow::onUpdaterState()
{
    using S = Updater::State;
    const S s = m_updater->state();
    const QString status = m_updater->statusText();
    m_bell->setToolTip(status);
    IconProvider::bind(m_bell, s == S::Ready || s == S::Available ? QStringLiteral("notification-new")
                                                                   : QStringLiteral("notification"));
    m_updateButton->setToolTip(status);
    m_updateButton->setVisible(s == S::Installing || s == S::Ready || s == S::Available || s == S::Failed);
    switch (s) {
    case S::Installing:
        m_updateButton->setText(tr("⟳ Updating..."));
        break;
    case S::Ready:
        m_updateButton->setText(tr("↻ Restart to update"));
        break;
    case S::Available:
        m_updateButton->setText(tr("⬇ Update available"));
        break;
    case S::Failed:
        m_updateButton->setText(tr("⚠ Update failed"));
        break;
    default:
        break;
    }
    if (!m_manualUpdateCheck || s == S::Checking)
        return;
    m_manualUpdateCheck = false;
    switch (s) {
    case S::UpToDate:
        QMessageBox::information(this, QStringLiteral("Visual Studio Linux"),
                                 status + u'\n' + u'\n' + tr("Version %1 (%2)").arg(QStringLiteral(VSL_VERSION), Updater::buildCommit().left(7)));
        break;
    case S::Available:
        if (QMessageBox::question(this, QStringLiteral("Visual Studio Linux"), status + u'\n' + tr("Download and install it now?"))
            == QMessageBox::Yes)
            m_updater->install();
        break;
    case S::Installing:
        m_output->show(QStringLiteral("Updates"));
        showDock(m_docks.value(QStringLiteral("output")));
        break;
    case S::Failed:
        QMessageBox::warning(this, QStringLiteral("Visual Studio Linux"), status);
        break;
    default:
        break;
    }
}

void MainWindow::restartForUpdate()
{
    // Reopen the same solution in the new version.
    QStringList args;
    if (m_solution && !m_solution->filePath.isEmpty())
        args << m_solution->filePath;
    m_updater->restart(this, args);
}
