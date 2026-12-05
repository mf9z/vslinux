#pragma once

#include "build/BuildManager.h"
#include "debug/Debugger.h"

#include <QHash>
#include <QMainWindow>
#include <QPointer>
#include <functional>
#include <memory>

class BreakpointsPane;
class CallStackPane;
class CommandSearch;
class DocumentTabs;
class EditorView;
class ErrorList;
class FindResults;
class LocalsPane;
class OutputPane;
class Project;
class PropertiesPane;
class QComboBox;
class QDockWidget;
class QLabel;
class QMenu;
class QProgressBar;
class QToolBar;
class QToolButton;
class Runner;
class Solution;
class SolutionExplorer;
class TaskList;
class TerminalPane;
class TitleBar;
class Updater;
class WatchPane;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    // Opens a .nsln / .nproj, a folder, or a source file.
    bool openPath(const QString &path);
    void newProject();
    void cloneRepository();
    // Shows the VS-style start window and acts on the choice.
    // Returns false if the user closed it without choosing anything.
    bool showStartWindow();
    // Sets a breakpoint and starts debugging (screenshots / smoke tests).
    void debugToLine(const QString &file, int line);

protected:
    void closeEvent(QCloseEvent *e) override;
    bool eventFilter(QObject *o, QEvent *e) override;
    void changeEvent(QEvent *e) override;

private:
    // ---- construction (MainWindow.cpp)
    QAction *act(const QString &id, const QString &text, const QString &icon = {},
                 const QKeySequence &shortcut = {}, std::function<void()> fn = {});
    QAction *a(const QString &id) const { return m_actions.value(id); }
    void createActions();
    void createMenus();
    void createToolbars();
    void createDocks();
    void createStatusBar();
    QDockWidget *makeDock(const QString &id, const QString &title, QWidget *content, Qt::DockWidgetArea area);
    void applyDefaultLayout();
    void showDock(QDockWidget *dock);
    void setActiveDock(QDockWidget *dock);
    void rebuildRecentMenus();
    void rebuildWindowMenu();
    void updateFrameCursor(const QPoint &globalPos);
    Qt::Edges edgesAt(const QPoint &globalPos) const;

    // ---- behaviour (MainWindowActions.cpp)
    bool openSolutionFile(const QString &path);
    bool openFolder(const QString &dir);
    EditorView *openFile(const QString &path, int line = 0, int column = 0);
    bool closeSolution();
    void adoptSolution(std::unique_ptr<Solution> s);
    void onSolutionChanged();
    void updateTitle();
    void updateConfigCombos();
    void saveSession();
    void restoreSession();
    void saveLayout();

    Project *currentProject() const;
    QString currentFile() const;
    QVector<Project *> projectsFor(const QString &scope) const;
    void runBuild(BuildManager::Action action, const QVector<Project *> &projects,
                  std::function<void(bool ok)> then = {}, std::shared_ptr<Project> loose = {});
    void buildFor(BuildManager::Action action, const QString &scope);
    void compileCurrentFile();
    void runCodeAnalysis();
    bool launchTarget(QString *program, QString *args, QString *workDir, QString *why);
    void startDebugging();
    void startWithoutDebugging();
    // Quick Run: compile the current C/C++ file on its own and run (or debug)
    // it, whether or not a solution is open. Like running "hello.cpp" in one click.
    void quickRun(bool debug);
    // Self-updater (scripts/install.sh installs): status bar, bell, Help menu.
    void setupUpdater();
    void checkForUpdates();
    void onUpdaterState();
    void restartForUpdate();
    void stopDebugging();
    void restartDebugging();
    void onDebuggerState(Debugger::State s);
    void onDebugLocation(const QString &file, int line);
    void switchLayout(bool debugMode);
    void updateActions();
    void setStatus(const QString &text, int timeoutMs = 0);
    void setStatusMode(const QString &mode);

    void onViewOpened(EditorView *v);
    void onCurrentViewChanged(EditorView *v);
    void onExplorerAction(const QString &action, const QString &project, const QString &path);
    void onExplorerSelection(int kind, const QString &project, const QString &path);
    void addNewItem(Project *p, const QString &dir = {});
    void addExistingItem(Project *p);
    void addNewProjectToSolution();
    void addExistingProjectToSolution();
    void showProjectProperties(Project *p);
    void showOptions(const QString &page = {});
    void findInFiles();
    void goToLine();
    void openCommandSearch();
    void showShortcuts();
    void navigateTo(const QString &file, int line, int column);
    QStringList flagsFor(const QString &file) const;

    // ---- state
    std::unique_ptr<Solution> m_solution;
    std::shared_ptr<Project> m_looseProject; // last single-file build
    QString m_config = QStringLiteral("Debug");
    QString m_platform = QStringLiteral("x64");
    QHash<QString, QAction *> m_actions;
    QVector<QAction *> m_debugOnly, m_notDebugging, m_needsEditor, m_needsSolution;

    TitleBar *m_titleBar = nullptr;
    class QMenuBar *m_menuBar = nullptr; // owned by the title bar; never call menuBar()
    CommandSearch *m_commandSearch = nullptr;
    DocumentTabs *m_docs = nullptr;
    SolutionExplorer *m_explorer = nullptr;
    PropertiesPane *m_properties = nullptr;
    OutputPane *m_output = nullptr;
    ErrorList *m_errors = nullptr;
    TaskList *m_tasks = nullptr;
    FindResults *m_find = nullptr;
    TerminalPane *m_terminal = nullptr;
    LocalsPane *m_locals = nullptr;
    LocalsPane *m_autos = nullptr;
    WatchPane *m_watch = nullptr;
    CallStackPane *m_callStack = nullptr;
    BreakpointsPane *m_breakpoints = nullptr;
    QHash<QString, QDockWidget *> m_docks;
    QPointer<QDockWidget> m_activeDock;

    QToolBar *m_standardBar = nullptr;
    QToolBar *m_debugBar = nullptr;
    QComboBox *m_configBox = nullptr;
    QComboBox *m_platformBox = nullptr;
    QToolButton *m_startButton = nullptr;
    QToolButton *m_bell = nullptr;
    QToolButton *m_updateButton = nullptr; // "Restart to update" etc.
    Updater *m_updater = nullptr;
    bool m_manualUpdateCheck = false;
    QMenu *m_recentFiles = nullptr;
    QMenu *m_recentSolutions = nullptr;
    QMenu *m_windowMenu = nullptr;
    QMenu *m_toolbarsMenu = nullptr;

    QLabel *m_statusText = nullptr;
    QProgressBar *m_buildProgress = nullptr;
    QWidget *m_statusBarWidget = nullptr;

    BuildManager *m_build = nullptr;
    Runner *m_runner = nullptr;
    Debugger *m_debugger = nullptr;
    QString m_selectedProject; // Solution Explorer selection
    int m_selKind = 0;
    QString m_selPath;
    QPointer<EditorView> m_debugView; // editor showing the current statement
    QString m_debugProgram;
    bool m_debugLayout = false;
    bool m_customFrame = false;
    bool m_restoringSession = false;
    QString m_savedExtraFlags; // restored after Analyze > Run Code Analysis
    bool m_analysisRun = false;
    bool m_breakOnEntryOnce = false;
};
