// Integration test: build a program, then debug it through GDB/MI.
#include "build/BuildManager.h"
#include "core/Settings.h"
#include "debug/BreakpointStore.h"
#include "debug/Debugger.h"
#include "project/ProjectTemplates.h"
#include "project/Solution.h"

#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

static const char kProgram[] = R"(#include <cstdio>

int square(int v)
{
    int result = v * v;
    return result;
}

int main()
{
    int answer = 42;
    int sq = square(answer);
    std::printf("%d\n", sq);
    return 3;
}
)";

class TestDebugger : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir;
    Solution m_sln;
    QString m_exe, m_src;

private slots:
    void initTestCase()
    {
        qRegisterMetaType<BuildManager::Summary>();
        if (QStandardPaths::findExecutable(QStringLiteral("gdb")).isEmpty()
            || QStandardPaths::findExecutable(QStringLiteral("g++")).isEmpty())
            QSKIP("gdb/g++ not installed");
        Settings::set(QStringLiteral("debug/externalConsole"), false);
        const ProjectTemplate *t = ProjectTemplates::find(QStringLiteral("console-cpp"));
        QString err;
        const QString sln = ProjectTemplates::create(*t, QStringLiteral("Dbg"), m_dir.path(), QStringLiteral("Dbg"), false, &err);
        QVERIFY2(!sln.isEmpty(), qPrintable(err));
        QVERIFY(m_sln.load(sln, &err));
        m_src = m_sln.startup()->sourceFiles().first();
        QFile f(m_src);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write(kProgram);
        f.close();
        BuildManager bm;
        QSignalSpy done(&bm, &BuildManager::finished);
        BuildManager::Request req;
        req.solution = &m_sln;
        bm.start(req);
        QVERIFY(!done.isEmpty() || done.wait(90000));
        QVERIFY(done.first().first().value<BuildManager::Summary>().ok());
        m_exe = m_sln.startup()->targetPath(m_sln.directory(), QStringLiteral("Debug"), QStringLiteral("x64"));
    }

    void breakpointStepAndInspect()
    {
        BreakpointStore::instance().clear();
        BreakpointStore::instance().add(m_src, 12); // int sq = square(answer);
        Debugger dbg;
        QSignalSpy states(&dbg, &Debugger::stateChanged);
        QSignalSpy where(&dbg, &Debugger::locationChanged);
        QSignalSpy locals(&dbg, &Debugger::localsUpdated);
        QSignalSpy exited(&dbg, &Debugger::exited);
        dbg.start(m_exe, {}, m_sln.startup()->directory());

        QTRY_VERIFY_WITH_TIMEOUT(dbg.state() == Debugger::State::Paused, 30000);
        QTRY_VERIFY_WITH_TIMEOUT(!where.isEmpty(), 5000);
        QCOMPARE(where.last().at(1).toInt(), 12);
        QVERIFY(QFileInfo(where.last().at(0).toString()) == QFileInfo(m_src));

        QTRY_VERIFY_WITH_TIMEOUT(!locals.isEmpty(), 5000);
        bool sawAnswer = false;
        for (const Variable &v : locals.last().first().value<QVector<Variable>>())
            sawAnswer |= v.name == u"answer" && v.value == u"42";
        QVERIFY(sawAnswer);

        bool evaluated = false;
        QString value;
        dbg.evaluate(QStringLiteral("answer * 2"), [&](bool ok, const QString &v) {
            evaluated = ok;
            value = v;
        });
        QTRY_VERIFY_WITH_TIMEOUT(evaluated, 5000);
        QCOMPARE(value, QStringLiteral("84"));

        // Step into square(), then out again.
        where.clear();
        dbg.stepInto();
        QTRY_VERIFY_WITH_TIMEOUT(!where.isEmpty() && dbg.state() == Debugger::State::Paused, 10000);
        QCOMPARE(where.last().at(1).toInt(), 5);
        QTRY_VERIFY_WITH_TIMEOUT(dbg.callStack().size() >= 2, 5000);
        QCOMPARE(dbg.callStack().first().function.section(u'(', 0, 0), QStringLiteral("square"));
        where.clear();
        dbg.stepOut();
        QTRY_VERIFY_WITH_TIMEOUT(!where.isEmpty() && dbg.state() == Debugger::State::Paused, 10000);
        QCOMPARE(where.last().at(1).toInt(), 12);

        dbg.continueExecution();
        QTRY_VERIFY_WITH_TIMEOUT(!exited.isEmpty(), 15000);
        QCOMPARE(exited.first().first().toInt(), 3);
        QTRY_VERIFY_WITH_TIMEOUT(dbg.state() == Debugger::State::NotRunning, 5000);
    }

    void stopWhileRunning()
    {
        BreakpointStore::instance().clear();
        BreakpointStore::instance().add(m_src, 5);
        Debugger dbg;
        dbg.start(m_exe, {}, m_sln.startup()->directory());
        QTRY_VERIFY_WITH_TIMEOUT(dbg.state() == Debugger::State::Paused, 30000);
        dbg.stop();
        QTRY_VERIFY_WITH_TIMEOUT(dbg.state() == Debugger::State::NotRunning, 10000);
    }
};

QTEST_GUILESS_MAIN(TestDebugger)
#include "tst_debugger.moc"
