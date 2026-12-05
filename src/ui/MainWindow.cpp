// MainWindow construction: actions, menus, toolbars, tool windows and the
// status bar. Behaviour (solutions, build, debug) lives in MainWindowActions.cpp.

#include "MainWindow.h"

#include "CommandSearch.h"
#include "TitleBar.h"
#include "build/Runner.h"
#include "core/IconProvider.h"
#include "core/Settings.h"
#include "core/ThemeManager.h"
#include "debug/BreakpointStore.h"
#include "dialogs/AboutDialog.h"
#include "editor/CodeEditor.h"
#include "editor/DocumentTabs.h"
#include "editor/EditorView.h"
#include "editor/FindBar.h"
#include "panels/DebugPanes.h"
#include "panels/ErrorList.h"
#include "panels/FindResults.h"
#include "panels/OutputPane.h"
#include "panels/PropertiesPane.h"
#include "panels/SolutionExplorer.h"
#include "panels/TaskList.h"
#include "panels/TerminalPane.h"
#include "panels/ToolWindowHeader.h"
#include "project/Solution.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCloseEvent>
#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QDockWidget>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QScreen>
#include <QStatusBar>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QUrl>
#include <QWindow>

namespace {

constexpr int kFrameMargin = 6;

// Undo/Copy/... act on whichever text widget has focus, falling back to the
// active editor (so menu clicks work after focus moved to the menu bar).
template<typename Fn>
void onFocusedText(EditorView *fallback, Fn fn)
{
    QWidget *w = QApplication::focusWidget();
    if (auto *pte = qobject_cast<QPlainTextEdit *>(w)) {
        fn(pte, static_cast<QLineEdit *>(nullptr));
        return;
    }
    if (auto *le = qobject_cast<QLineEdit *>(w)) {
        fn(static_cast<QPlainTextEdit *>(nullptr), le);
        return;
    }
    if (fallback)
        fn(static_cast<QPlainTextEdit *>(fallback->editor()), static_cast<QLineEdit *>(nullptr));
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setObjectName(QStringLiteral("MainWindow"));
    setWindowIcon(QIcon(QStringLiteral(":/icons/app/vslinux.svg")));
    setWindowTitle(QStringLiteral("Visual Studio Linux"));
    setDockNestingEnabled(true);
    setDockOptions(QMainWindow::AllowTabbedDocks | QMainWindow::AllowNestedDocks | QMainWindow::AnimatedDocks
                   | QMainWindow::GroupedDragging);
    setTabPosition(Qt::AllDockWidgetAreas, QTabWidget::South);
    setCorner(Qt::BottomRightCorner, Qt::RightDockWidgetArea);
    setCorner(Qt::TopRightCorner, Qt::RightDockWidgetArea);

    m_customFrame = Settings::flag(QStringLiteral("env/customTitleBar"));
    if (m_customFrame) {
        setWindowFlag(Qt::FramelessWindowHint);
        setMouseTracking(true);
        qApp->installEventFilter(this);
    }

    m_build = new BuildManager(this);
    m_runner = new Runner(this);
    m_debugger = new Debugger(this);

    m_docs = new DocumentTabs(this);
    setCentralWidget(m_docs);

    createDocks();
    createActions();
    createMenus();
    createToolbars();
    createStatusBar();
    m_commandSearch = new CommandSearch(m_menuBar, this);

    // Restore geometry and tool window layout.
    QSettings &raw = Settings::instance().raw();
    if (!restoreGeometry(raw.value(QStringLiteral("window/geometry")).toByteArray())) {
        const QRect avail = screen() ? screen()->availableGeometry() : QRect(0, 0, 1600, 900);
        resize(avail.size() * 0.85);
        move(avail.center() - rect().center());
    }
    applyDefaultLayout();
    restoreState(raw.value(QStringLiteral("window/state")).toByteArray());
    m_debugBar->hide();

    // ---------------------------------------------------------------- wiring
    EditorView::flagsProvider = [this](const QString &file) { return flagsFor(file); };

    connect(m_docs, &DocumentTabs::viewOpened, this, &MainWindow::onViewOpened);
    connect(m_docs, &DocumentTabs::currentViewChanged, this, &MainWindow::onCurrentViewChanged);
    connect(m_docs, &DocumentTabs::documentSaved, this, [this](const QString &path) {
        setStatus(tr("Item(s) Saved"), 4000);
        if (m_solution && m_solution->projectForFile(path))
            m_tasks->scan({path});
        Settings::instance().pushRecent(QStringLiteral("files"), path);
    });
    connect(m_docs, &DocumentTabs::viewClosed, this, [this](const QString &) {
        rebuildWindowMenu();
        updateActions();
    });

    connect(m_explorer, &SolutionExplorer::openFileRequested, this, [this](const QString &p) { openFile(p); });
    connect(m_explorer, &SolutionExplorer::actionRequested, this, &MainWindow::onExplorerAction);
    connect(m_explorer, &SolutionExplorer::selectionInfo, this, &MainWindow::onExplorerSelection);
    connect(m_properties, &PropertiesPane::projectPropertiesRequested, this, [this](const QString &name) {
        if (m_solution)
            showProjectProperties(m_solution->project(name));
    });

    auto nav = [this](const QString &f, int l, int c) { navigateTo(f, l, c); };
    connect(m_output, &OutputPane::navigateRequested, this, nav);
    connect(m_errors, &ErrorList::navigateRequested, this, nav);
    connect(m_tasks, &TaskList::navigateRequested, this, nav);
    connect(m_find, &FindResults::navigateRequested, this, nav);
    connect(m_breakpoints, &BreakpointsPane::navigateRequested, this, nav);

    // Build
    connect(m_build, &BuildManager::started, this, [this](const QString &verb) {
        m_output->clear(QStringLiteral("Build"));
        m_output->show(QStringLiteral("Build"));
        m_errors->clearBuild();
        for (EditorView *v : m_docs->views())
            v->setBuildDiagnostics({});
        showDock(m_docks.value(QStringLiteral("output")));
        setStatus(tr("%1 started...").arg(verb));
        m_buildProgress->setValue(0);
        m_buildProgress->show();
        updateActions();
    });
    connect(m_build, &BuildManager::output, this, [this](const QString &l) { m_output->append(QStringLiteral("Build"), l); });
    connect(m_build, &BuildManager::diagnostic, m_errors, &ErrorList::addBuild);
    connect(m_build, &BuildManager::progress, this, [this](int done, int total) {
        m_buildProgress->setMaximum(qMax(1, total));
        m_buildProgress->setValue(done);
    });

    // Run without debugging
    connect(m_runner, &Runner::output, this, [this](const QString &t) {
        m_output->append(QStringLiteral("Debug"), t, false);
        m_output->show(QStringLiteral("Debug"));
    });

    // Debugger
    connect(m_debugger, &Debugger::stateChanged, this, &MainWindow::onDebuggerState);
    connect(m_debugger, &Debugger::locationChanged, this, &MainWindow::onDebugLocation);
    connect(m_debugger, &Debugger::output, this, [this](const QString &t) { m_output->append(QStringLiteral("Debug"), t); });
    connect(m_debugger, &Debugger::programOutput, this, [this](const QString &t) {
        m_output->append(QStringLiteral("Debug"), t, false);
    });
    connect(m_debugger, &Debugger::callStackUpdated, this, [this](const QVector<StackFrame> &f, int cur) {
        m_callStack->setFrames(f, cur, QFileInfo(m_debugProgram).fileName());
    });
    connect(m_debugger, &Debugger::localsUpdated, m_locals, &LocalsPane::setVariables);
    connect(m_debugger, &Debugger::localsUpdated, m_autos, &LocalsPane::setVariables);
    connect(m_debugger, &Debugger::refreshWatches, m_watch, &WatchPane::refresh);
    connect(m_callStack, &CallStackPane::frameActivated, m_debugger, &Debugger::selectFrame);
    connect(m_debugger, &Debugger::exceptionRaised, this, [this](const QString &title, const QString &details) {
        QMessageBox box(this);
        box.setWindowTitle(tr("Exception Unhandled"));
        box.setIcon(QMessageBox::Critical);
        box.setText(QStringLiteral("<b>%1</b>").arg(title.toHtmlEscaped()));
        box.setInformativeText(details);
        box.addButton(tr("Continue"), QMessageBox::AcceptRole);
        QPushButton *brk = box.addButton(tr("Break"), QMessageBox::RejectRole);
        box.setDefaultButton(brk);
        box.exec();
        if (box.clickedButton() != brk)
            m_debugger->continueExecution();
    });
    connect(m_debugger, &Debugger::exited, this, [this](int code) {
        m_output->append(QStringLiteral("Debug"), tr("The program '%1' has exited with code %2 (0x%3).")
                                                      .arg(m_debugProgram)
                                                      .arg(code)
                                                      .arg(QString::number(uint(code), 16)));
    });
    connect(&BreakpointStore::instance(), &BreakpointStore::changed, m_breakpoints, &BreakpointsPane::refresh);
    connect(&BreakpointStore::instance(), &BreakpointStore::cleared, m_breakpoints, &BreakpointsPane::refresh);

    connect(&Settings::instance(), &Settings::changed, this, [this](const QString &key) {
        if (key == u"env/statusBar")
            statusBar()->setVisible(Settings::flag(key));
    });
    statusBar()->setVisible(Settings::flag(QStringLiteral("env/statusBar")));

    BreakpointStore::instance().deserialize(raw.value(QStringLiteral("debug/breakpoints")).toStringList());
    rebuildRecentMenus();
    updateTitle();
    updateConfigCombos();
    updateActions();
    setStatus(tr("Ready"));
    setupUpdater();
}

MainWindow::~MainWindow()
{
    EditorView::flagsProvider = nullptr;
}

// ------------------------------------------------------------------ actions

QAction *MainWindow::act(const QString &id, const QString &text, const QString &icon, const QKeySequence &shortcut,
                         std::function<void()> fn)
{
    auto *action = new QAction(text, this);
    action->setObjectName(id);
    if (!icon.isEmpty())
        IconProvider::bind(action, icon);
    if (!shortcut.isEmpty()) {
        action->setShortcut(shortcut);
        action->setShortcutContext(Qt::WindowShortcut);
    }
    if (fn)
        connect(action, &QAction::triggered, this, [fn = std::move(fn)] { fn(); });
    addAction(action); // shortcuts work even when the menu bar is hidden
    m_actions.insert(id, action);
    return action;
}

void MainWindow::createActions()
{
    auto view = [this] { return m_docs->currentView(); };
    auto editor = [this]() -> CodeEditor * {
        EditorView *v = m_docs->currentView();
        return v ? v->editor() : nullptr;
    };

    // ---- File
    act(QStringLiteral("file.newProject"), tr("&Project..."), QStringLiteral("new-project"), QKeySequence(tr("Ctrl+Shift+N")),
        [this] { newProject(); });
    act(QStringLiteral("file.newFile"), tr("&File..."), QStringLiteral("new-file"), QKeySequence::New, [this] {
        m_docs->newUntitled();
    });
    act(QStringLiteral("file.openSolution"), tr("&Project/Solution..."), QStringLiteral("open"), QKeySequence(tr("Ctrl+Shift+O")),
        [this] {
            const QString p = QFileDialog::getOpenFileName(this, tr("Open Project/Solution"),
                                                           Settings::str(QStringLiteral("env/projectsLocation")),
                                                           tr("Visual Studio Linux Solutions (*.nsln *.nproj);;All Files (*)"));
            if (!p.isEmpty())
                openPath(p);
        });
    act(QStringLiteral("file.openFolder"), tr("F&older..."), QStringLiteral("open-folder"), QKeySequence(tr("Ctrl+Shift+Alt+O")),
        [this] {
            const QString d = QFileDialog::getExistingDirectory(this, tr("Open Folder"), QDir::homePath());
            if (!d.isEmpty())
                openPath(d);
        });
    act(QStringLiteral("file.openFile"), tr("&File..."), QStringLiteral("open"), QKeySequence::Open, [this] {
        const QStringList files = QFileDialog::getOpenFileNames(
            this, tr("Open File"), m_solution ? m_solution->directory() : QDir::homePath(),
            tr("C/C++ Files (*.c *.cc *.cpp *.cxx *.h *.hh *.hpp *.hxx *.inl);;All Files (*)"));
        for (const QString &f : files)
            openFile(f);
    });
    act(QStringLiteral("file.clone"), tr("C&lone Repository..."), QStringLiteral("git-clone"), {}, [this] { cloneRepository(); });
    act(QStringLiteral("file.startWindow"), tr("Start Window"), QStringLiteral("home"), {}, [this] { showStartWindow(); });
    act(QStringLiteral("file.addNewProject"), tr("&New Project..."), QStringLiteral("new-project"), {},
        [this] { addNewProjectToSolution(); });
    act(QStringLiteral("file.addExistingProject"), tr("&Existing Project..."), QStringLiteral("add-existing"), {},
        [this] { addExistingProjectToSolution(); });
    act(QStringLiteral("file.close"), tr("&Close"), QStringLiteral("close"), QKeySequence(tr("Ctrl+F4")), [this] {
        if (m_docs->count())
            m_docs->closeView(m_docs->currentIndex());
    });
    act(QStringLiteral("file.closeSolution"), tr("Close Solu&tion"), {}, {}, [this] { closeSolution(); });
    act(QStringLiteral("file.save"), tr("&Save"), QStringLiteral("save"), QKeySequence::Save, [this, view] {
        if (EditorView *v = view())
            m_docs->saveView(v);
    });
    act(QStringLiteral("file.saveAs"), tr("Save &As..."), {}, {}, [this, view] {
        if (EditorView *v = view())
            m_docs->saveViewAs(v);
    });
    act(QStringLiteral("file.saveAll"), tr("Save A&ll"), QStringLiteral("save-all"), QKeySequence(tr("Ctrl+Shift+S")),
        [this] { m_docs->saveAll(); });
    act(QStringLiteral("file.exit"), tr("E&xit"), {}, QKeySequence(tr("Alt+F4")), [this] { close(); });

    // ---- Edit
    act(QStringLiteral("edit.undo"), tr("&Undo"), QStringLiteral("undo"), QKeySequence::Undo, [view] {
        onFocusedText(view(), [](QPlainTextEdit *p, QLineEdit *l) { p ? p->undo() : l->undo(); });
    });
    act(QStringLiteral("edit.redo"), tr("&Redo"), QStringLiteral("redo"), QKeySequence(tr("Ctrl+Y")), [view] {
        onFocusedText(view(), [](QPlainTextEdit *p, QLineEdit *l) { p ? p->redo() : l->redo(); });
    });
    act(QStringLiteral("edit.cut"), tr("Cu&t"), QStringLiteral("cut"), QKeySequence::Cut, [view] {
        onFocusedText(view(), [](QPlainTextEdit *p, QLineEdit *l) { p ? p->cut() : l->cut(); });
    });
    act(QStringLiteral("edit.copy"), tr("&Copy"), QStringLiteral("copy"), QKeySequence::Copy, [view] {
        onFocusedText(view(), [](QPlainTextEdit *p, QLineEdit *l) { p ? p->copy() : l->copy(); });
    });
    act(QStringLiteral("edit.paste"), tr("&Paste"), QStringLiteral("paste"), QKeySequence::Paste, [view] {
        onFocusedText(view(), [](QPlainTextEdit *p, QLineEdit *l) { p ? p->paste() : l->paste(); });
    });
    act(QStringLiteral("edit.delete"), tr("&Delete"), QStringLiteral("delete"), {}, [view] {
        onFocusedText(view(), [](QPlainTextEdit *p, QLineEdit *l) { p ? p->textCursor().removeSelectedText() : l->del(); });
    });
    act(QStringLiteral("edit.selectAll"), tr("Select A&ll"), {}, QKeySequence::SelectAll, [view] {
        onFocusedText(view(), [](QPlainTextEdit *p, QLineEdit *l) { p ? p->selectAll() : l->selectAll(); });
    });
    act(QStringLiteral("edit.find"), tr("&Quick Find"), QStringLiteral("search"), QKeySequence::Find, [view] {
        if (EditorView *v = view())
            v->findBar()->open(false);
    });
    act(QStringLiteral("edit.replace"), tr("Quick &Replace"), QStringLiteral("replace"), QKeySequence(tr("Ctrl+H")), [view] {
        if (EditorView *v = view())
            v->findBar()->open(true);
    });
    act(QStringLiteral("edit.findNext"), tr("Find Next"), {}, QKeySequence(tr("F3")), [view] {
        if (EditorView *v = view())
            v->findBar()->findNext(false);
    });
    act(QStringLiteral("edit.findPrev"), tr("Find Previous"), {}, QKeySequence(tr("Shift+F3")), [view] {
        if (EditorView *v = view())
            v->findBar()->findNext(true);
    });
    act(QStringLiteral("edit.findInFiles"), tr("Find in &Files"), QStringLiteral("find-in-files"), QKeySequence(tr("Ctrl+Shift+F")),
        [this] { findInFiles(); });
    act(QStringLiteral("edit.goToLine"), tr("&Go To Line..."), QStringLiteral("go-to"), QKeySequence(tr("Ctrl+G")),
        [this] { goToLine(); });
    act(QStringLiteral("edit.formatDocument"), tr("Format &Document"), QStringLiteral("format"), QKeySequence(tr("Ctrl+K, Ctrl+D")),
        [editor] {
            if (CodeEditor *e = editor())
                e->formatDocument();
        });
    act(QStringLiteral("edit.comment"), tr("Comment Selection"), QStringLiteral("comment"), QKeySequence(tr("Ctrl+K, Ctrl+C")),
        [editor] {
            if (CodeEditor *e = editor())
                e->toggleComment(true, false);
        });
    act(QStringLiteral("edit.uncomment"), tr("Uncomment Selection"), QStringLiteral("uncomment"), QKeySequence(tr("Ctrl+K, Ctrl+U")),
        [editor] {
            if (CodeEditor *e = editor())
                e->toggleComment(false, true);
        });
    act(QStringLiteral("edit.toggleComment"), tr("Toggle Line Comment"), {}, QKeySequence(tr("Ctrl+K, Ctrl+/")), [editor] {
        if (CodeEditor *e = editor())
            e->toggleComment(false, false);
    });
    act(QStringLiteral("edit.duplicate"), tr("D&uplicate"), {}, QKeySequence(tr("Ctrl+D")), [editor] {
        if (CodeEditor *e = editor())
            e->duplicateLine();
    });
    act(QStringLiteral("edit.deleteLine"), tr("Delete Line"), {}, QKeySequence(tr("Ctrl+Shift+L")), [editor] {
        if (CodeEditor *e = editor())
            e->deleteLine();
    });
    act(QStringLiteral("edit.indent"), tr("Increase Line Indent"), QStringLiteral("indent"), {}, [editor] {
        if (CodeEditor *e = editor())
            e->indentSelection(false);
    });
    act(QStringLiteral("edit.outdent"), tr("Decrease Line Indent"), QStringLiteral("outdent"), {}, [editor] {
        if (CodeEditor *e = editor())
            e->indentSelection(true);
    });
    act(QStringLiteral("edit.toggleBookmark"), tr("Toggle Bookmark"), QStringLiteral("bookmark"), QKeySequence(tr("Ctrl+K, Ctrl+K")),
        [editor] {
            if (CodeEditor *e = editor())
                e->toggleBookmarkAtCursor();
        });
    act(QStringLiteral("edit.nextBookmark"), tr("Next Bookmark"), {}, QKeySequence(tr("Ctrl+K, Ctrl+N")), [editor] {
        if (CodeEditor *e = editor())
            e->nextBookmark(false);
    });
    act(QStringLiteral("edit.prevBookmark"), tr("Previous Bookmark"), {}, QKeySequence(tr("Ctrl+K, Ctrl+P")), [editor] {
        if (CodeEditor *e = editor())
            e->nextBookmark(true);
    });
    act(QStringLiteral("edit.toggleOutlining"), tr("Toggle Outlining Expansion"), {}, QKeySequence(tr("Ctrl+M, Ctrl+M")), [editor] {
        if (CodeEditor *e = editor())
            e->toggleFoldAtCursor();
    });
    act(QStringLiteral("edit.collapseAll"), tr("Collapse to Definitions"), {}, QKeySequence(tr("Ctrl+M, Ctrl+O")), [editor] {
        if (CodeEditor *e = editor())
            e->foldAll(true);
    });
    act(QStringLiteral("edit.expandAll"), tr("Expand All Outlining"), {}, QKeySequence(tr("Ctrl+M, Ctrl+L")), [editor] {
        if (CodeEditor *e = editor())
            e->foldAll(false);
    });
    act(QStringLiteral("edit.completeWord"), tr("Complete Word"), QStringLiteral("snippet"), QKeySequence(tr("Ctrl+Space")),
        [editor] {
            if (CodeEditor *e = editor())
                e->triggerCompletion();
        });
    act(QStringLiteral("edit.zoomIn"), tr("Zoom In"), {}, QKeySequence(tr("Ctrl+Shift+.")), [editor] {
        if (CodeEditor *e = editor())
            e->zoomBy(1);
    });
    act(QStringLiteral("edit.zoomOut"), tr("Zoom Out"), {}, QKeySequence(tr("Ctrl+Shift+,")), [editor] {
        if (CodeEditor *e = editor())
            e->zoomBy(-1);
    });
    act(QStringLiteral("edit.zoomReset"), tr("Reset Zoom"), {}, QKeySequence(tr("Ctrl+0")), [editor] {
        if (CodeEditor *e = editor())
            e->setZoomPercent(100);
    });

    // ---- View
    auto dockAction = [this](const QString &id, const QString &dock, const QString &text, const QString &icon,
                             const QKeySequence &sc) {
        act(id, text, icon, sc, [this, dock] { showDock(m_docks.value(dock)); });
    };
    dockAction(QStringLiteral("view.solutionExplorer"), QStringLiteral("explorer"), tr("Solution E&xplorer"),
               QStringLiteral("solution"), QKeySequence(tr("Ctrl+Alt+L")));
    dockAction(QStringLiteral("view.properties"), QStringLiteral("properties"), tr("Properties &Window"),
               QStringLiteral("properties"), QKeySequence(tr("F4")));
    dockAction(QStringLiteral("view.output"), QStringLiteral("output"), tr("&Output"), QStringLiteral("output"),
               QKeySequence(tr("Ctrl+Alt+O")));
    dockAction(QStringLiteral("view.errorList"), QStringLiteral("errors"), tr("E&rror List"), QStringLiteral("error-list"),
               QKeySequence(tr("Ctrl+\\, Ctrl+E")));
    dockAction(QStringLiteral("view.taskList"), QStringLiteral("tasks"), tr("Tas&k List"), QStringLiteral("task-list"),
               QKeySequence(tr("Ctrl+\\, T")));
    dockAction(QStringLiteral("view.findResults"), QStringLiteral("find"), tr("Find &Results"), QStringLiteral("find-results"), {});
    dockAction(QStringLiteral("view.terminal"), QStringLiteral("terminal"), tr("Te&rminal"), QStringLiteral("terminal"),
               QKeySequence(tr("Ctrl+`")));
    act(QStringLiteral("view.back"), tr("Navigate &Backward"), QStringLiteral("back"), QKeySequence(tr("Ctrl+-")),
        [this] { m_docs->navigateBack(); });
    act(QStringLiteral("view.forward"), tr("Navigate &Forward"), QStringLiteral("forward"), QKeySequence(tr("Ctrl+Shift+-")),
        [this] { m_docs->navigateForward(); });
    act(QStringLiteral("view.fullScreen"), tr("F&ull Screen"), {}, QKeySequence(tr("Shift+Alt+Return")), [this] {
        isFullScreen() ? showNormal() : showFullScreen();
    });
    act(QStringLiteral("view.commandSearch"), tr("Feature Search"), QStringLiteral("search"), QKeySequence(tr("Ctrl+Q")),
        [this] { openCommandSearch(); });
    act(QStringLiteral("view.searchExplorer"), tr("Search Solution Explorer"), {}, QKeySequence(tr("Ctrl+;")), [this] {
        showDock(m_docks.value(QStringLiteral("explorer")));
        m_explorer->focusSearch();
    });

    // ---- Git
    act(QStringLiteral("git.clone"), tr("&Clone Repository..."), QStringLiteral("git-clone"), {}, [this] { cloneRepository(); });
    act(QStringLiteral("git.status"), tr("Git &Status"), QStringLiteral("git-branch"), {}, [this] {
        showDock(m_docks.value(QStringLiteral("terminal")));
        m_terminal->runCommand(QStringLiteral("git status"));
    });
    act(QStringLiteral("git.log"), tr("View Branch &History"), {}, {}, [this] {
        showDock(m_docks.value(QStringLiteral("terminal")));
        m_terminal->runCommand(QStringLiteral("git --no-pager log --oneline --graph --decorate -n 40"));
    });
    act(QStringLiteral("git.init"), tr("Create Git &Repository..."), {}, {}, [this] {
        if (!m_solution)
            return;
        if (QMessageBox::question(this, tr("Create a Git repository"),
                                  tr("Initialize a Git repository in\n%1?").arg(m_solution->directory()))
            != QMessageBox::Yes)
            return;
        showDock(m_docks.value(QStringLiteral("terminal")));
        m_terminal->setWorkingDirectory(m_solution->directory());
        m_terminal->runCommand(QStringLiteral("git init && git add -A && git status --short"));
    });

    // ---- Project
    act(QStringLiteral("project.addNewItem"), tr("Add New Item..."), QStringLiteral("new-file"), QKeySequence(tr("Ctrl+Shift+A")),
        [this] { addNewItem(currentProject()); });
    act(QStringLiteral("project.addExistingItem"), tr("Add Existing Item..."), QStringLiteral("add-existing"),
        QKeySequence(tr("Shift+Alt+A")), [this] { addExistingItem(currentProject()); });
    act(QStringLiteral("project.setStartup"), tr("Set as Startup Project"), {}, {}, [this] {
        if (Project *p = currentProject(); p && m_solution) {
            m_solution->startupProject = p->name;
            m_solution->save();
            m_solution->notifyChanged();
        }
    });
    act(QStringLiteral("project.properties"), tr("&Properties"), QStringLiteral("properties"), QKeySequence(tr("Alt+F7")),
        [this] { showProjectProperties(currentProject()); });

    // ---- Build
    act(QStringLiteral("build.solution"), tr("&Build Solution"), QStringLiteral("build"), QKeySequence(tr("Ctrl+Shift+B")),
        [this] { buildFor(BuildManager::Action::Build, QStringLiteral("solution")); });
    act(QStringLiteral("build.rebuildSolution"), tr("&Rebuild Solution"), QStringLiteral("rebuild"), {},
        [this] { buildFor(BuildManager::Action::Rebuild, QStringLiteral("solution")); });
    act(QStringLiteral("build.cleanSolution"), tr("&Clean Solution"), QStringLiteral("clean"), {},
        [this] { buildFor(BuildManager::Action::Clean, QStringLiteral("solution")); });
    act(QStringLiteral("build.project"), tr("B&uild Project"), {}, QKeySequence(tr("Ctrl+B")),
        [this] { buildFor(BuildManager::Action::Build, QStringLiteral("project")); });
    act(QStringLiteral("build.rebuildProject"), tr("R&ebuild Project"), {}, {},
        [this] { buildFor(BuildManager::Action::Rebuild, QStringLiteral("project")); });
    act(QStringLiteral("build.cleanProject"), tr("C&lean Project"), {}, {},
        [this] { buildFor(BuildManager::Action::Clean, QStringLiteral("project")); });
    act(QStringLiteral("build.compile"), tr("Co&mpile"), {}, QKeySequence(tr("Ctrl+F7")), [this] { compileCurrentFile(); });
    act(QStringLiteral("build.cancel"), tr("Cancel"), QStringLiteral("cancel-build"), QKeySequence(tr("Ctrl+Break")),
        [this] { m_build->cancel(); });

    // ---- Debug
    act(QStringLiteral("debug.start"), tr("&Start Debugging"), QStringLiteral("start"), QKeySequence(tr("F5")),
        [this] { startDebugging(); });
    act(QStringLiteral("debug.startNoDebug"), tr("Start &Without Debugging"), QStringLiteral("start-nodebug"),
        QKeySequence(tr("Ctrl+F5")), [this] { startWithoutDebugging(); });
    act(QStringLiteral("debug.quickRun"), tr("&Quick Run Current File"), QStringLiteral("quick-run"),
        QKeySequence(tr("Ctrl+Alt+N")), [this] { quickRun(false); });
    a(QStringLiteral("debug.quickRun"))->setIconText(tr("Quick Run"));
    a(QStringLiteral("debug.quickRun"))->setToolTip(tr("Quick Run (Ctrl+Alt+N): compile and run the current file on its own"));
    act(QStringLiteral("debug.quickDebug"), tr("Quick &Debug Current File"), QStringLiteral("start"), {},
        [this] { quickRun(true); });
    act(QStringLiteral("debug.stop"), tr("Stop D&ebugging"), QStringLiteral("stop"), QKeySequence(tr("Shift+F5")),
        [this] { stopDebugging(); });
    act(QStringLiteral("debug.restart"), tr("&Restart"), QStringLiteral("restart"), QKeySequence(tr("Ctrl+Shift+F5")),
        [this] { restartDebugging(); });
    act(QStringLiteral("debug.pause"), tr("Break &All"), QStringLiteral("pause"), QKeySequence(tr("Ctrl+Alt+Break")),
        [this] { m_debugger->pause(); });
    act(QStringLiteral("debug.stepInto"), tr("Step &Into"), QStringLiteral("step-into"), QKeySequence(tr("F11")), [this] {
        if (m_debugger->state() == Debugger::State::Paused)
            m_debugger->stepInto();
        else if (!m_debugger->isActive()) {
            m_breakOnEntryOnce = true;
            startDebugging();
        }
    });
    act(QStringLiteral("debug.stepOver"), tr("Step &Over"), QStringLiteral("step-over"), QKeySequence(tr("F10")), [this] {
        if (m_debugger->state() == Debugger::State::Paused)
            m_debugger->stepOver();
        else if (!m_debugger->isActive()) {
            m_breakOnEntryOnce = true;
            startDebugging();
        }
    });
    act(QStringLiteral("debug.stepOut"), tr("Step O&ut"), QStringLiteral("step-out"), QKeySequence(tr("Shift+F11")),
        [this] { m_debugger->stepOut(); });
    act(QStringLiteral("debug.runToCursor"), tr("Run To &Cursor"), {}, QKeySequence(tr("Ctrl+F10")), [this, view] {
        EditorView *v = view();
        if (!v || v->isUntitled())
            return;
        if (m_debugger->state() == Debugger::State::Paused)
            m_debugger->runToCursor(v->filePath(), v->editor()->currentLine());
    });
    act(QStringLiteral("debug.showNext"), tr("Show Ne&xt Statement"), QStringLiteral("show-next"), QKeySequence(tr("Alt+*")),
        [this] {
            const QVector<StackFrame> &f = m_debugger->callStack();
            const int cur = m_debugger->currentFrame();
            if (cur >= 0 && cur < f.size() && !f[cur].file.isEmpty())
                navigateTo(f[cur].file, f[cur].line, 1);
        });
    act(QStringLiteral("debug.toggleBreakpoint"), tr("Toggle &Breakpoint"), QStringLiteral("breakpoint"), QKeySequence(tr("F9")),
        [editor] {
            if (CodeEditor *e = editor())
                e->toggleBreakpointAtCursor();
        });
    act(QStringLiteral("debug.deleteAllBreakpoints"), tr("&Delete All Breakpoints"), {}, QKeySequence(tr("Ctrl+Shift+F9")), [this] {
        if (BreakpointStore::instance().all().isEmpty())
            return;
        if (QMessageBox::question(this, QStringLiteral("Visual Studio Linux"), tr("Do you want to delete all breakpoints?"))
            == QMessageBox::Yes)
            BreakpointStore::instance().clear();
    });
    act(QStringLiteral("debug.addWatch"), tr("Add &Watch"), QStringLiteral("watch"), {}, [this, editor] {
        if (CodeEditor *e = editor()) {
            const QString sel = e->textCursor().selectedText();
            m_watch->addExpression(sel.isEmpty() ? e->wordUnderCursor() : sel);
            showDock(m_docks.value(QStringLiteral("watch")));
        }
    });
    dockAction(QStringLiteral("debug.windows.breakpoints"), QStringLiteral("breakpoints"), tr("&Breakpoints"),
               QStringLiteral("breakpoints-window"), QKeySequence(tr("Ctrl+Alt+B")));
    dockAction(QStringLiteral("debug.windows.autos"), QStringLiteral("autos"), tr("&Autos"), QStringLiteral("locals"),
               QKeySequence(tr("Ctrl+Alt+V, A")));
    dockAction(QStringLiteral("debug.windows.locals"), QStringLiteral("locals"), tr("&Locals"), QStringLiteral("locals"),
               QKeySequence(tr("Ctrl+Alt+V, L")));
    dockAction(QStringLiteral("debug.windows.watch"), QStringLiteral("watch"), tr("&Watch 1"), QStringLiteral("watch"),
               QKeySequence(tr("Ctrl+Alt+W, 1")));
    dockAction(QStringLiteral("debug.windows.callStack"), QStringLiteral("callstack"), tr("Call &Stack"),
               QStringLiteral("callstack"), QKeySequence(tr("Ctrl+Alt+C")));
    dockAction(QStringLiteral("debug.windows.output"), QStringLiteral("output"), tr("&Output"), QStringLiteral("output"), {});
    act(QStringLiteral("debug.options"), tr("&Options..."), QStringLiteral("settings"), {},
        [this] { showOptions(QStringLiteral("Debugging/General")); });

    // ---- Test / Analyze
    act(QStringLiteral("test.runAll"), tr("&Run All Tests (CTest)"), QStringLiteral("start"), QKeySequence(tr("Ctrl+R, A")), [this] {
        if (!m_solution)
            return;
        showDock(m_docks.value(QStringLiteral("terminal")));
        m_terminal->setWorkingDirectory(m_solution->directory());
        m_terminal->runCommand(QStringLiteral("ctest --output-on-failure || echo 'No CTest configuration found.'"));
    });
    act(QStringLiteral("analyze.run"), tr("Run Code &Analysis on Solution"), QStringLiteral("search"), {},
        [this] { runCodeAnalysis(); });

    // ---- Tools / Window / Help
    act(QStringLiteral("tools.terminal"), tr("Developer &Terminal"), QStringLiteral("terminal"), {}, [this] {
        showDock(m_docks.value(QStringLiteral("terminal")));
    });
    act(QStringLiteral("tools.options"), tr("&Options..."), QStringLiteral("settings"), {}, [this] { showOptions(); });
    act(QStringLiteral("tools.themes"), tr("&Themes..."), QStringLiteral("theme"), {},
        [this] { showOptions(QStringLiteral("Environment/Themes")); });
    act(QStringLiteral("window.closeAll"), tr("C&lose All Tabs"), {}, QKeySequence(tr("Ctrl+Shift+W")),
        [this] { m_docs->closeAll(); });
    act(QStringLiteral("window.resetLayout"), tr("&Reset Window Layout"), QStringLiteral("layout"), {}, [this] {
        if (QMessageBox::question(this, QStringLiteral("Visual Studio Linux"),
                                  tr("Are you sure you want to restore the default window layout?"))
            == QMessageBox::Yes)
            applyDefaultLayout();
    });
    act(QStringLiteral("window.nextTab"), tr("Next Document"), {}, QKeySequence(tr("Ctrl+Tab")), [this] {
        if (m_docs->count() > 1)
            m_docs->setCurrentIndex((m_docs->currentIndex() + 1) % m_docs->count());
    });
    act(QStringLiteral("window.prevTab"), tr("Previous Document"), {}, QKeySequence(tr("Ctrl+Shift+Tab")), [this] {
        if (m_docs->count() > 1)
            m_docs->setCurrentIndex((m_docs->currentIndex() + m_docs->count() - 1) % m_docs->count());
    });
    act(QStringLiteral("help.view"), tr("View &Help"), QStringLiteral("help"), QKeySequence(tr("F1")), [] {
        QDesktopServices::openUrl(QUrl(QStringLiteral("https://gcc.gnu.org/onlinedocs/")));
    });
    act(QStringLiteral("help.cppref"), tr("C++ &Reference"), {}, {}, [] {
        QDesktopServices::openUrl(QUrl(QStringLiteral("https://en.cppreference.com/")));
    });
    act(QStringLiteral("help.shortcuts"), tr("&Keyboard Shortcuts"), QStringLiteral("keyword"), {}, [this] { showShortcuts(); });
    act(QStringLiteral("help.checkUpdates"), tr("Check for &Updates..."), QStringLiteral("refresh"), {},
        [this] { checkForUpdates(); });
    act(QStringLiteral("help.about"), tr("&About Visual Studio Linux"), QStringLiteral("info"), {}, [this] {
        AboutDialog(this).exec();
    });

    // Enable/visibility groups (see updateActions()).
    for (const char *id : {"debug.stop", "debug.restart", "debug.pause", "debug.stepOut", "debug.runToCursor", "debug.showNext"})
        m_debugOnly << a(QString::fromLatin1(id));
    for (const char *id : {"build.solution", "build.rebuildSolution", "build.cleanSolution", "build.project",
                           "build.rebuildProject", "build.cleanProject", "build.compile", "debug.startNoDebug",
                           "debug.quickRun", "debug.quickDebug",
                           "analyze.run"})
        m_notDebugging << a(QString::fromLatin1(id));
    for (const char *id : {"file.save", "file.saveAs", "file.close", "edit.find", "edit.replace", "edit.goToLine",
                           "edit.formatDocument", "edit.comment", "edit.uncomment", "edit.duplicate", "edit.toggleBookmark",
                           "debug.toggleBreakpoint"})
        m_needsEditor << a(QString::fromLatin1(id));
    for (const char *id : {"file.closeSolution", "file.addNewProject", "file.addExistingProject", "project.addNewItem",
                           "project.addExistingItem", "project.setStartup", "project.properties", "test.runAll", "git.init"})
        m_needsSolution << a(QString::fromLatin1(id));
}

void MainWindow::createMenus()
{
    QMenuBar *mb = new QMenuBar;
    m_menuBar = mb;
    auto add = [this](QMenu *m, std::initializer_list<const char *> ids) {
        for (const char *id : ids) {
            if (!*id)
                m->addSeparator();
            else if (QAction *x = a(QString::fromLatin1(id)))
                m->addAction(x);
        }
    };

    QMenu *file = mb->addMenu(tr("&File"));
    QMenu *fnew = file->addMenu(IconProvider::icon(QStringLiteral("new-project")), tr("&New"));
    add(fnew, {"file.newProject", "file.newFile"});
    QMenu *fopen = file->addMenu(IconProvider::icon(QStringLiteral("open")), tr("&Open"));
    add(fopen, {"file.openSolution", "file.openFolder", "", "file.openFile"});
    add(file, {"file.clone", "file.startWindow", ""});
    QMenu *fadd = file->addMenu(tr("A&dd"));
    add(fadd, {"file.addNewProject", "file.addExistingProject"});
    add(file, {"", "file.close", "file.closeSolution", "", "file.save", "file.saveAs", "file.saveAll", ""});
    m_recentFiles = file->addMenu(tr("Recent &Files"));
    m_recentSolutions = file->addMenu(tr("Recent Projects and Solu&tions"));
    add(file, {"", "file.exit"});

    QMenu *edit = mb->addMenu(tr("&Edit"));
    QMenu *goTo = edit->addMenu(tr("&Go To"));
    add(goTo, {"edit.goToLine"});
    QMenu *fr = edit->addMenu(IconProvider::icon(QStringLiteral("search")), tr("&Find and Replace"));
    add(fr, {"edit.find", "edit.replace", "", "edit.findNext", "edit.findPrev", "", "edit.findInFiles"});
    add(edit, {"", "edit.undo", "edit.redo", "", "edit.cut", "edit.copy", "edit.paste", "", "edit.duplicate", "edit.delete",
               "edit.selectAll", ""});
    QMenu *bm = edit->addMenu(IconProvider::icon(QStringLiteral("bookmark")), tr("&Bookmarks"));
    add(bm, {"edit.toggleBookmark", "edit.nextBookmark", "edit.prevBookmark"});
    QMenu *adv = edit->addMenu(tr("Ad&vanced"));
    add(adv, {"edit.formatDocument", "", "edit.comment", "edit.uncomment", "edit.toggleComment", "", "edit.indent",
              "edit.outdent", "edit.deleteLine", "", "edit.zoomIn", "edit.zoomOut", "edit.zoomReset"});
    QMenu *outl = edit->addMenu(tr("O&utlining"));
    add(outl, {"edit.toggleOutlining", "edit.collapseAll", "edit.expandAll"});
    QMenu *isense = edit->addMenu(tr("&IntelliSense"));
    add(isense, {"edit.completeWord"});

    QMenu *view = mb->addMenu(tr("&View"));
    add(view, {"view.solutionExplorer", "", "view.errorList", "view.output", "view.taskList", "view.findResults",
               "view.terminal", "", "view.properties", ""});
    m_toolbarsMenu = view->addMenu(tr("&Toolbars"));
    add(view, {"view.fullScreen", "", "view.back", "view.forward", "", "view.commandSearch"});

    QMenu *git = mb->addMenu(tr("&Git"));
    add(git, {"git.clone", "git.init", "", "git.status", "git.log"});

    QMenu *proj = mb->addMenu(tr("&Project"));
    add(proj, {"project.addNewItem", "project.addExistingItem", "", "file.addNewProject", "", "project.setStartup", "",
               "project.properties"});

    QMenu *build = mb->addMenu(tr("&Build"));
    add(build, {"build.solution", "build.rebuildSolution", "build.cleanSolution", "", "build.project",
                "build.rebuildProject", "build.cleanProject", "", "build.compile", "build.cancel"});

    QMenu *debug = mb->addMenu(tr("&Debug"));
    QMenu *dw = debug->addMenu(tr("&Windows"));
    add(dw, {"debug.windows.breakpoints", "debug.windows.output", "", "debug.windows.watch", "debug.windows.autos", "debug.windows.locals",
             "debug.windows.callStack"});
    add(debug, {"", "debug.start", "debug.startNoDebug", "debug.quickRun", "debug.quickDebug", "debug.stop", "debug.restart", "debug.pause", "", "debug.stepInto",
                "debug.stepOver", "debug.stepOut", "debug.runToCursor", "debug.showNext", "", "debug.addWatch", "",
                "debug.toggleBreakpoint", "debug.deleteAllBreakpoints", "", "debug.options"});

    QMenu *test = mb->addMenu(tr("Te&st"));
    add(test, {"test.runAll"});
    QMenu *analyze = mb->addMenu(tr("A&nalyze"));
    add(analyze, {"analyze.run"});

    QMenu *tools = mb->addMenu(tr("&Tools"));
    QMenu *cmd = tools->addMenu(tr("&Command Line"));
    add(cmd, {"tools.terminal"});
    add(tools, {"", "tools.themes", "tools.options"});

    m_windowMenu = mb->addMenu(tr("&Window"));
    connect(m_windowMenu, &QMenu::aboutToShow, this, &MainWindow::rebuildWindowMenu);
    QMenu *help = mb->addMenu(tr("&Help"));
    add(help, {"help.view", "help.cppref", "", "help.shortcuts", "", "help.checkUpdates", "help.about"});

    connect(file, &QMenu::aboutToShow, this, &MainWindow::rebuildRecentMenus);

    if (m_customFrame) {
        m_titleBar = new TitleBar(mb, this, true);
        setMenuWidget(m_titleBar);
    } else {
        // Native frame: still show the VS-style bar (menu + search) below it.
        m_titleBar = new TitleBar(mb, this, false);
        setMenuWidget(m_titleBar);
    }
    connect(m_titleBar, &TitleBar::searchActivated, this, &MainWindow::openCommandSearch);
}

void MainWindow::createToolbars()
{
    m_standardBar = addToolBar(tr("Standard"));
    m_standardBar->setObjectName(QStringLiteral("StandardToolbar"));
    m_standardBar->setIconSize(QSize(16, 16));
    m_standardBar->setMovable(true);
    m_standardBar->addAction(a(QStringLiteral("view.back")));
    m_standardBar->addAction(a(QStringLiteral("view.forward")));
    m_standardBar->addSeparator();
    m_standardBar->addAction(a(QStringLiteral("file.newProject")));
    m_standardBar->addAction(a(QStringLiteral("file.openSolution")));
    m_standardBar->addAction(a(QStringLiteral("file.save")));
    m_standardBar->addAction(a(QStringLiteral("file.saveAll")));
    m_standardBar->addSeparator();
    m_standardBar->addAction(a(QStringLiteral("edit.undo")));
    m_standardBar->addAction(a(QStringLiteral("edit.redo")));
    m_standardBar->addSeparator();

    m_configBox = new QComboBox(m_standardBar);
    m_configBox->setToolTip(tr("Solution Configurations"));
    m_configBox->setMinimumWidth(90);
    m_configBox->setFocusPolicy(Qt::NoFocus);
    m_standardBar->addWidget(m_configBox);
    m_platformBox = new QComboBox(m_standardBar);
    m_platformBox->setToolTip(tr("Solution Platforms"));
    m_platformBox->setMinimumWidth(64);
    m_platformBox->setFocusPolicy(Qt::NoFocus);
    m_standardBar->addWidget(m_platformBox);
    m_standardBar->addSeparator();

    m_startButton = new QToolButton(m_standardBar);
    m_startButton->setObjectName(QStringLiteral("StartButton"));
    // Not setDefaultAction(): the button reads "Local GDB Debugger" like VS's
    // "Local Windows Debugger", while the menu item says "Start Debugging".
    m_startButton->setText(tr("Local GDB Debugger"));
    m_startButton->setToolTip(tr("Start Debugging (F5)"));
    IconProvider::bind(m_startButton, QStringLiteral("start"));
    connect(m_startButton, &QToolButton::clicked, a(QStringLiteral("debug.start")), &QAction::trigger);
    connect(a(QStringLiteral("debug.start")), &QAction::changed, m_startButton,
            [this] { m_startButton->setEnabled(a(QStringLiteral("debug.start"))->isEnabled()); });
    m_startButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_startButton->setPopupMode(QToolButton::MenuButtonPopup);
    auto *startMenu = new QMenu(m_startButton);
    startMenu->addAction(a(QStringLiteral("debug.start")));
    startMenu->addAction(a(QStringLiteral("debug.startNoDebug")));
    startMenu->addAction(a(QStringLiteral("debug.quickRun")));
    startMenu->addAction(a(QStringLiteral("debug.quickDebug")));
    startMenu->addSeparator();
    startMenu->addAction(a(QStringLiteral("project.properties")));
    m_startButton->setMenu(startMenu);
    m_standardBar->addWidget(m_startButton);
    m_standardBar->addAction(a(QStringLiteral("debug.startNoDebug")));
    auto *quickRunButton = new QToolButton(m_standardBar);
    quickRunButton->setObjectName(QStringLiteral("QuickRunButton"));
    quickRunButton->setDefaultAction(a(QStringLiteral("debug.quickRun")));
    quickRunButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_standardBar->addWidget(quickRunButton);
    m_standardBar->addSeparator();
    m_standardBar->addAction(a(QStringLiteral("build.solution")));
    m_standardBar->addAction(a(QStringLiteral("edit.comment")));
    m_standardBar->addAction(a(QStringLiteral("edit.uncomment")));
    m_standardBar->addAction(a(QStringLiteral("edit.toggleBookmark")));

    m_debugBar = addToolBar(tr("Debug"));
    m_debugBar->setObjectName(QStringLiteral("DebugToolbar"));
    m_debugBar->setIconSize(QSize(16, 16));
    for (const char *id : {"debug.pause", "debug.stop", "debug.restart", "", "debug.showNext", "debug.stepInto",
                           "debug.stepOver", "debug.stepOut"}) {
        if (!*id)
            m_debugBar->addSeparator();
        else
            m_debugBar->addAction(a(QString::fromLatin1(id)));
    }

    m_toolbarsMenu->addAction(m_standardBar->toggleViewAction());
    m_toolbarsMenu->addAction(m_debugBar->toggleViewAction());

    connect(m_configBox, &QComboBox::currentTextChanged, this, [this](const QString &c) {
        if (c.isEmpty())
            return;
        m_config = c;
        onExplorerSelection(0, {}, {});
    });
    connect(m_platformBox, &QComboBox::currentTextChanged, this, [this](const QString &p) {
        if (!p.isEmpty())
            m_platform = p;
    });
}

QDockWidget *MainWindow::makeDock(const QString &id, const QString &title, QWidget *content, Qt::DockWidgetArea area)
{
    auto *dock = new QDockWidget(title, this);
    dock->setObjectName(QStringLiteral("dock.") + id);
    dock->setWidget(content);
    dock->setTitleBarWidget(new ToolWindowHeader(dock));
    dock->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);
    addDockWidget(area, dock);
    m_docks.insert(id, dock);
    content->installEventFilter(this);
    return dock;
}

void MainWindow::createDocks()
{
    m_explorer = new SolutionExplorer;
    m_properties = new PropertiesPane;
    m_output = new OutputPane;
    m_errors = new ErrorList;
    m_tasks = new TaskList;
    m_find = new FindResults;
    m_terminal = new TerminalPane;
    m_locals = new LocalsPane;
    m_autos = new LocalsPane(true);
    m_watch = new WatchPane(m_debugger);
    m_callStack = new CallStackPane;
    m_breakpoints = new BreakpointsPane;

    makeDock(QStringLiteral("explorer"), tr("Solution Explorer"), m_explorer, Qt::RightDockWidgetArea);
    makeDock(QStringLiteral("properties"), tr("Properties"), m_properties, Qt::RightDockWidgetArea);
    makeDock(QStringLiteral("errors"), tr("Error List"), m_errors, Qt::BottomDockWidgetArea);
    makeDock(QStringLiteral("output"), tr("Output"), m_output, Qt::BottomDockWidgetArea);
    makeDock(QStringLiteral("tasks"), tr("Task List"), m_tasks, Qt::BottomDockWidgetArea);
    makeDock(QStringLiteral("find"), tr("Find Results"), m_find, Qt::BottomDockWidgetArea);
    makeDock(QStringLiteral("terminal"), tr("Terminal"), m_terminal, Qt::BottomDockWidgetArea);
    makeDock(QStringLiteral("autos"), tr("Autos"), m_autos, Qt::BottomDockWidgetArea);
    makeDock(QStringLiteral("locals"), tr("Locals"), m_locals, Qt::BottomDockWidgetArea);
    makeDock(QStringLiteral("watch"), tr("Watch 1"), m_watch, Qt::BottomDockWidgetArea);
    makeDock(QStringLiteral("callstack"), tr("Call Stack"), m_callStack, Qt::BottomDockWidgetArea);
    makeDock(QStringLiteral("breakpoints"), tr("Breakpoints"), m_breakpoints, Qt::BottomDockWidgetArea);

    // Highlight the header of the tool window that has focus, like VS.
    connect(qApp, &QApplication::focusChanged, this, [this](QWidget *, QWidget *now) {
        QDockWidget *found = nullptr;
        for (QWidget *w = now; w; w = w->parentWidget())
            if (auto *d = qobject_cast<QDockWidget *>(w)) {
                found = d;
                break;
            }
        if (found || (now && m_docs->isAncestorOf(now)))
            setActiveDock(found);
    });
}

void MainWindow::applyDefaultLayout()
{
    // Right: Solution Explorer over Properties. Bottom: Error List / Output /
    // Task List / Find Results / Terminal tabbed; debug windows tabbed beside.
    auto d = [this](const char *id) { return m_docks.value(QString::fromLatin1(id)); };
    for (QDockWidget *dock : std::as_const(m_docks)) {
        dock->setFloating(false);
        removeDockWidget(dock);
    }
    addDockWidget(Qt::RightDockWidgetArea, d("explorer"));
    addDockWidget(Qt::RightDockWidgetArea, d("properties"));
    splitDockWidget(d("explorer"), d("properties"), Qt::Vertical);
    addDockWidget(Qt::BottomDockWidgetArea, d("errors"));
    for (const char *id : {"output", "tasks", "find", "terminal"})
        tabifyDockWidget(d("errors"), d(id));
    addDockWidget(Qt::BottomDockWidgetArea, d("autos"));
    tabifyDockWidget(d("autos"), d("locals"));
    tabifyDockWidget(d("locals"), d("watch"));
    addDockWidget(Qt::BottomDockWidgetArea, d("callstack"));
    tabifyDockWidget(d("callstack"), d("breakpoints"));
    splitDockWidget(d("autos"), d("callstack"), Qt::Horizontal);
    for (QDockWidget *dock : std::as_const(m_docks))
        dock->show();
    for (const char *id : {"autos", "locals", "watch", "callstack", "breakpoints", "tasks", "find", "terminal"})
        d(id)->hide();
    d("output")->raise();
    resizeDocks({d("explorer")}, {340}, Qt::Horizontal);
    resizeDocks({d("explorer"), d("properties")}, {520, 260}, Qt::Vertical);
    resizeDocks({d("errors")}, {220}, Qt::Vertical);
}

void MainWindow::showDock(QDockWidget *dock)
{
    if (!dock)
        return;
    dock->show();
    dock->raise();
    if (dock->widget())
        dock->widget()->setFocus();
    setActiveDock(dock);
}

void MainWindow::setActiveDock(QDockWidget *dock)
{
    if (m_activeDock == dock)
        return;
    if (m_activeDock)
        if (auto *h = qobject_cast<ToolWindowHeader *>(m_activeDock->titleBarWidget()))
            h->setActive(false);
    m_activeDock = dock;
    if (dock)
        if (auto *h = qobject_cast<ToolWindowHeader *>(dock->titleBarWidget()))
            h->setActive(true);
}

void MainWindow::createStatusBar()
{
    QStatusBar *sb = statusBar();
    sb->setObjectName(QStringLiteral("StatusBar"));
    sb->setSizeGripEnabled(false);
    sb->setProperty("mode", QStringLiteral("idle"));

    auto *icon = new QLabel(sb);
    icon->setPixmap(IconProvider::instance().pixmap(QStringLiteral("ok"), 14, devicePixelRatioF()));
    m_statusText = new QLabel(tr("Ready"), sb);
    sb->addWidget(icon);
    sb->addWidget(m_statusText, 1);

    m_buildProgress = new QProgressBar(sb);
    m_buildProgress->setMaximumWidth(140);
    m_buildProgress->setMaximumHeight(12);
    m_buildProgress->setTextVisible(false);
    m_buildProgress->hide();
    sb->addPermanentWidget(m_buildProgress);

    auto mk = [sb](const QString &text, const QString &tip) {
        auto *b = new QToolButton(sb);
        b->setText(text);
        b->setToolTip(tip);
        b->setAutoRaise(true);
        b->setCursor(Qt::PointingHandCursor);
        return b;
    };
    QToolButton *scm = mk(tr("↑ Add to Source Control ▴"), tr("Create a Git repository for this solution"));
    connect(scm, &QToolButton::clicked, a(QStringLiteral("git.init")), &QAction::trigger);
    QToolButton *repo = mk(tr("⎇ Select Repository ▴"), tr("Show Git status in the terminal"));
    connect(repo, &QToolButton::clicked, a(QStringLiteral("git.status")), &QAction::trigger);
    m_updateButton = mk(QString(), QString());
    m_updateButton->setObjectName(QStringLiteral("UpdateButton"));
    m_updateButton->hide();
    m_bell = new QToolButton(sb);
    m_bell->setAutoRaise(true);
    IconProvider::bind(m_bell, QStringLiteral("notification"));
    m_bell->setToolTip(tr("No new notifications"));
    sb->addPermanentWidget(m_updateButton);
    sb->addPermanentWidget(scm);
    sb->addPermanentWidget(repo);
    sb->addPermanentWidget(m_bell);
}

// ------------------------------------------------------------------ menus

void MainWindow::rebuildRecentMenus()
{
    auto fill = [this](QMenu *menu, const QString &list) {
        menu->clear();
        const QStringList items = Settings::instance().recent(list);
        int n = 1;
        for (const QString &p : items) {
            const QString label = (n < 10 ? QStringLiteral("&%1 ").arg(n) : QStringLiteral("%1 ").arg(n)) + p;
            menu->addAction(label, this, [this, p] { openPath(p); });
            ++n;
        }
        menu->setEnabled(!items.isEmpty());
    };
    fill(m_recentFiles, QStringLiteral("files"));
    fill(m_recentSolutions, QStringLiteral("solutions"));
}

void MainWindow::rebuildWindowMenu()
{
    m_windowMenu->clear();
    m_windowMenu->addAction(a(QStringLiteral("window.closeAll")));
    m_windowMenu->addAction(a(QStringLiteral("window.resetLayout")));
    m_windowMenu->addSeparator();
    m_windowMenu->addAction(a(QStringLiteral("window.nextTab")));
    m_windowMenu->addAction(a(QStringLiteral("window.prevTab")));
    const auto views = m_docs->views();
    if (!views.isEmpty())
        m_windowMenu->addSeparator();
    int n = 1;
    for (EditorView *v : views) {
        QAction *x = m_windowMenu->addAction(QStringLiteral("&%1 %2").arg(n++).arg(v->displayName()), this, [this, v] {
            m_docs->setCurrentWidget(v);
        });
        x->setCheckable(true);
        x->setChecked(v == m_docs->currentView());
        if (n > 9)
            break;
    }
}

// ------------------------------------------------------------------ frame

Qt::Edges MainWindow::edgesAt(const QPoint &globalPos) const
{
    if (!m_customFrame || isMaximized() || isFullScreen())
        return {};
    const QRect g = frameGeometry();
    Qt::Edges e;
    if (globalPos.x() - g.left() < kFrameMargin)
        e |= Qt::LeftEdge;
    if (g.right() - globalPos.x() < kFrameMargin)
        e |= Qt::RightEdge;
    if (globalPos.y() - g.top() < kFrameMargin)
        e |= Qt::TopEdge;
    if (g.bottom() - globalPos.y() < kFrameMargin)
        e |= Qt::BottomEdge;
    return e;
}

void MainWindow::updateFrameCursor(const QPoint &globalPos)
{
    const Qt::Edges e = edgesAt(globalPos);
    Qt::CursorShape shape = Qt::ArrowCursor;
    if (e == (Qt::LeftEdge | Qt::TopEdge) || e == (Qt::RightEdge | Qt::BottomEdge))
        shape = Qt::SizeFDiagCursor;
    else if (e == (Qt::RightEdge | Qt::TopEdge) || e == (Qt::LeftEdge | Qt::BottomEdge))
        shape = Qt::SizeBDiagCursor;
    else if (e & (Qt::LeftEdge | Qt::RightEdge))
        shape = Qt::SizeHorCursor;
    else if (e & (Qt::TopEdge | Qt::BottomEdge))
        shape = Qt::SizeVerCursor;
    if (e) {
        if (!QApplication::overrideCursor() || QApplication::overrideCursor()->shape() != shape) {
            if (QApplication::overrideCursor())
                QApplication::changeOverrideCursor(shape);
            else
                QApplication::setOverrideCursor(shape);
        }
    } else if (QApplication::overrideCursor() && property("frameCursor").toBool()) {
        QApplication::restoreOverrideCursor();
    }
    setProperty("frameCursor", bool(e));
}

bool MainWindow::eventFilter(QObject *o, QEvent *e)
{
    if (m_customFrame && o->isWidgetType()) {
        auto *w = static_cast<QWidget *>(o);
        if (w->window() == this) {
            if (e->type() == QEvent::MouseMove) {
                auto *me = static_cast<QMouseEvent *>(e);
                if (me->buttons() == Qt::NoButton)
                    updateFrameCursor(me->globalPosition().toPoint());
            } else if (e->type() == QEvent::MouseButtonPress) {
                auto *me = static_cast<QMouseEvent *>(e);
                const Qt::Edges edges = edgesAt(me->globalPosition().toPoint());
                if (edges && me->button() == Qt::LeftButton && windowHandle()) {
                    windowHandle()->startSystemResize(edges);
                    return true;
                }
            } else if (e->type() == QEvent::Leave && o == this && property("frameCursor").toBool()) {
                QApplication::restoreOverrideCursor();
                setProperty("frameCursor", false);
            }
        }
    }
    return QMainWindow::eventFilter(o, e);
}

void MainWindow::changeEvent(QEvent *e)
{
    QMainWindow::changeEvent(e);
    if (e->type() == QEvent::WindowStateChange && m_customFrame)
        setContentsMargins(isMaximized() ? QMargins() : QMargins(1, 1, 1, 1));
}
