// End-to-end Quick Run: open a lone hello-world main.cpp (no solution), press
// Quick Run, and check that GCC builds it and the program's output arrives.
#include "build/BuildManager.h"
#include "build/Runner.h"
#include "core/Settings.h"
#include "core/ThemeManager.h"
#include "ui/MainWindow.h"

#include <QAction>
#include <QFile>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

class TestQuickRun : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase()
    {
        Q_INIT_RESOURCE(resources);
        ThemeManager::instance().loadThemes();
        ThemeManager::instance().setTheme(QStringLiteral("Dark"));
        if (QStandardPaths::findExecutable(QStringLiteral("g++")).isEmpty())
            QSKIP("g++ not installed");
        // Capture the program's output instead of opening a terminal window.
        Settings::set(QStringLiteral("debug/terminal"), QStringLiteral("none"));
    }

    void runHelloWorld()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString src = dir.filePath(QStringLiteral("main.cpp"));
        QFile f(src);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("#include <iostream>\n\nint main()\n{\n    std::cout << \"Hello World!\\n\";\n    return 0;\n}\n");
        f.close();

        MainWindow w;
        w.openPath(src);
        auto *runner = w.findChild<Runner *>();
        QVERIFY(runner);
        QString output;
        connect(runner, &Runner::output, this, [&output](const QString &t) { output += t; });
        QSignalSpy finished(runner, &Runner::finished);

        auto *quickRun = w.findChild<QAction *>(QStringLiteral("debug.quickRun"));
        QVERIFY(quickRun);
        QVERIFY(quickRun->isEnabled());
        quickRun->trigger();

        QVERIFY(finished.count() > 0 || finished.wait(90000));
        QCOMPARE(finished.first().first().toInt(), 0);
        QVERIFY2(output.contains(QStringLiteral("Hello World!")), qPrintable(output));
        QVERIFY(QFileInfo::exists(dir.filePath(QStringLiteral("main"))));
    }

    void reportsCompileErrors()
    {
        QTemporaryDir dir;
        const QString src = dir.filePath(QStringLiteral("broken.cpp"));
        QFile f(src);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("int main() { return undefined_name; }\n");
        f.close();

        MainWindow w;
        w.openPath(src);
        auto *runner = w.findChild<Runner *>();
        QSignalSpy finished(runner, &Runner::finished);
        QSignalSpy built(w.findChild<BuildManager *>(), &BuildManager::finished);
        w.findChild<QAction *>(QStringLiteral("debug.quickRun"))->trigger();
        QVERIFY(built.count() > 0 || built.wait(90000));
        // The build failed, so nothing is run.
        QTest::qWait(200);
        QCOMPARE(finished.count(), 0);
        QVERIFY(!QFileInfo::exists(dir.filePath(QStringLiteral("broken"))));
    }
};

QTEST_MAIN(TestQuickRun)
#include "tst_quickrun.moc"
