#include "core/Settings.h"
#include "core/ThemeManager.h"
#include "dialogs/NewProjectDialog.h"
#include "dialogs/OptionsDialog.h"
#include "dialogs/StartWindow.h"
#include "ui/MainWindow.h"

#include <QAction>
#include <QApplication>
#include <QCommandLineParser>
#include <QFileInfo>
#include <QFont>
#include <QIcon>
#include <QTimer>
#include <QWidget>

int main(int argc, char *argv[])
{
    // Resources live in the vslcore static library and must be registered.
    Q_INIT_RESOURCE(resources);
    QApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("VisualStudioLinux"));
    QApplication::setOrganizationName(QStringLiteral("VisualStudioLinux"));
    QApplication::setApplicationVersion(QStringLiteral(VSL_VERSION));
    QApplication::setApplicationDisplayName(QStringLiteral("Visual Studio Linux"));
    QApplication::setDesktopFileName(QStringLiteral("vslinux"));
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/app/vslinux.svg")));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("A Visual Studio 2022 style C/C++ IDE for Linux"));
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption noStart(QStringLiteral("no-start-window"), QStringLiteral("Skip the start window."));
    QCommandLineOption theme(QStringLiteral("theme"), QStringLiteral("Use the given color theme."), QStringLiteral("name"));
    // Used by docs/screenshots and CI smoke tests: render a window, save it, quit.
    QCommandLineOption shot(QStringLiteral("screenshot"), QStringLiteral("Save a screenshot to <file> and exit."), QStringLiteral("file"));
    QCommandLineOption shotOf(QStringLiteral("screenshot-of"),
                              QStringLiteral("main | start | options | themes | newproject (default: main)."), QStringLiteral("window"),
                              QStringLiteral("main"));
    QCommandLineOption shotDelay(QStringLiteral("screenshot-delay"), QStringLiteral("Delay before the screenshot (ms)."),
                                 QStringLiteral("ms"), QStringLiteral("2500"));
    QCommandLineOption shotSize(QStringLiteral("screenshot-size"), QStringLiteral("Window size WxH."), QStringLiteral("size"),
                                QStringLiteral("1600x900"));
    parser.addOption(noStart);
    parser.addOption(theme);
    parser.addOption(shot);
    parser.addOption(shotOf);
    parser.addOption(shotDelay);
    QCommandLineOption shotDebug(QStringLiteral("screenshot-debug-at"), QStringLiteral("Break at <file:line> before the screenshot."),
                                 QStringLiteral("file:line"));
    parser.addOption(shotSize);
    parser.addOption(shotDebug);
    QCommandLineOption shotQuickRun(QStringLiteral("screenshot-quick-run"),
                                    QStringLiteral("Quick Run the opened file before the screenshot."));
    parser.addOption(shotQuickRun);
    parser.addPositionalArgument(QStringLiteral("path"), QStringLiteral("Solution, project, folder or file to open."), QStringLiteral("[path...]"));
    parser.process(app);

    // UI font: Segoe UI's role on Linux is played by whatever the desktop
    // uses; only the size is configurable.
    if (const int pt = Settings::integer(QStringLiteral("env/uiFontSize")); pt > 0) {
        QFont f = QApplication::font();
        f.setPointSize(pt);
        QApplication::setFont(f);
    }

    ThemeManager &tm = ThemeManager::instance();
    tm.loadThemes();
    const QString wanted = parser.isSet(theme) ? parser.value(theme) : Settings::str(QStringLiteral("env/theme"));
    const QString savedTheme = Settings::str(QStringLiteral("env/theme"));
    if (!tm.setTheme(wanted))
        tm.setTheme(QStringLiteral("Dark"));
    if (parser.isSet(theme)) // --theme is for this session only
        Settings::set(QStringLiteral("env/theme"), savedTheme);

    MainWindow w;

    if (parser.isSet(shot)) {
        const QString file = parser.value(shot);
        const QString what = parser.value(shotOf);
        const QStringList wh = parser.value(shotSize).split(u'x');
        const QSize size(wh.value(0).toInt(), wh.value(1).toInt());
        QWidget *target = &w;
        if (what == u"start")
            target = new StartWindow;
        else if (what == u"options")
            target = new OptionsDialog(nullptr, QStringLiteral("Text Editor/General"));
        else if (what == u"themes")
            target = new OptionsDialog(nullptr, QStringLiteral("Environment/Themes"));
        else if (what == u"newproject")
            target = new NewProjectDialog;
        if (target == &w) {
            w.resize(size);
            for (const QString &p : parser.positionalArguments())
                w.openPath(QFileInfo(p).absoluteFilePath());
            if (parser.isSet(shotDebug)) {
                const QString spec = parser.value(shotDebug);
                Settings::set(QStringLiteral("debug/externalConsole"), false);
                w.debugToLine(QFileInfo(spec.section(u':', 0, -2)).absoluteFilePath(), spec.section(u':', -1).toInt());
            }
            if (parser.isSet(shotQuickRun)) {
                Settings::set(QStringLiteral("debug/terminal"), QStringLiteral("none")); // output into the IDE
                QTimer::singleShot(200, &w, [&w] {
                    if (auto *quick = w.findChild<QAction *>(QStringLiteral("debug.quickRun")))
                        quick->trigger();
                });
            }
        }
        target->show();
        QTimer::singleShot(parser.value(shotDelay).toInt(), &app, [target, file] {
            const bool ok = target->grab().save(file);
            QApplication::exit(ok ? 0 : 1);
        });
        return app.exec();
    }
    const QStringList paths = parser.positionalArguments();
    if (!paths.isEmpty()) {
        w.show();
        for (const QString &p : paths)
            w.openPath(QFileInfo(p).absoluteFilePath());
    } else if (!parser.isSet(noStart) && Settings::flag(QStringLiteral("env/showStartWindow"))) {
        // Like VS: the start window comes first; closing it exits.
        if (!w.showStartWindow())
            return 0;
        w.show();
    } else {
        w.show();
    }
    return app.exec();
}
