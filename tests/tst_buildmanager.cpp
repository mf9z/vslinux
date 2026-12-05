// Integration test: drives the real GCC toolchain through BuildManager.
#include "build/BuildManager.h"
#include "core/Settings.h"
#include "project/ProjectTemplates.h"
#include "project/Solution.h"

#include <QProcess>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>

class TestBuildManager : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;
    Solution m_sln;

    BuildManager::Summary run(BuildManager::Action action, QStringList *outLines = nullptr,
                              QVector<Diagnostic> *diags = nullptr)
    {
        BuildManager bm;
        QSignalSpy done(&bm, &BuildManager::finished);
        if (outLines)
            connect(&bm, &BuildManager::output, this, [outLines](const QString &l) { outLines->append(l); });
        if (diags)
            connect(&bm, &BuildManager::diagnostic, this, [diags](const Diagnostic &d) { diags->append(d); });
        BuildManager::Request req;
        req.solution = &m_sln;
        req.configuration = QStringLiteral("Debug");
        req.platform = QStringLiteral("x64");
        req.action = action;
        bm.start(req);
        // An up-to-date build finishes synchronously inside start().
        if (done.isEmpty() && !done.wait(90000))
            return {};
        return done.first().first().value<BuildManager::Summary>();
    }

private slots:
    void initTestCase()
    {
        qRegisterMetaType<BuildManager::Summary>();
        if (QStandardPaths::findExecutable(QStringLiteral("g++")).isEmpty())
            QSKIP("g++ not installed");
        const ProjectTemplate *t = ProjectTemplates::find(QStringLiteral("console-cpp"));
        QString err;
        const QString sln = ProjectTemplates::create(*t, QStringLiteral("Hello"), m_dir.path(), QStringLiteral("Hello"), false, &err);
        QVERIFY2(!sln.isEmpty(), qPrintable(err));
        QVERIFY2(m_sln.load(sln, &err), qPrintable(err));
    }
    void buildAndRun()
    {
        QStringList out;
        const auto s = run(BuildManager::Action::Build, &out);
        QVERIFY2(s.ok(), qPrintable(out.join(u'\n')));
        QCOMPARE(s.succeeded, 1);
        QVERIFY(out.join(u'\n').contains(QStringLiteral("========== Build: 1 succeeded")));
        const QString exe = m_sln.startup()->targetPath(m_sln.directory(), QStringLiteral("Debug"), QStringLiteral("x64"));
        QVERIFY2(QFileInfo(exe).isExecutable(), qPrintable(exe));
        QProcess p;
        p.start(exe, {});
        QVERIFY(p.waitForFinished(10000));
        QCOMPARE(QString::fromLocal8Bit(p.readAllStandardOutput()).trimmed(), QStringLiteral("Hello World!"));
    }
    void upToDate()
    {
        QStringList out;
        const auto s = run(BuildManager::Action::Build, &out);
        QVERIFY(s.ok());
        QVERIFY2(s.upToDate == 1, qPrintable(out.join(u'\n')));
        QCOMPARE(s.succeeded, 0);
    }
    void headerChangeTriggersRebuild()
    {
        Project *p = m_sln.startup();
        const QString header = p->directory() + QStringLiteral("/greeting.h");
        {
            QFile f(header);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("#pragma once\n#define GREETING \"Hello World!\"\n");
        }
        const QString src = p->sourceFiles().first();
        QFile f(src);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QString code = QString::fromUtf8(f.readAll());
        f.close();
        code.replace(QStringLiteral("#include <iostream>"), QStringLiteral("#include <iostream>\n#include \"greeting.h\""));
        code.replace(QStringLiteral("\"Hello World!\\n\""), QStringLiteral("GREETING \"\\n\""));
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write(code.toUtf8());
        f.close();
        QVERIFY(run(BuildManager::Action::Build).succeeded == 1);
        QVERIFY(run(BuildManager::Action::Build).upToDate == 1);
        QThread::msleep(1100); // mtime resolution on some filesystems
        QFile h(header);
        QVERIFY(h.open(QIODevice::WriteOnly | QIODevice::Truncate));
        h.write("#pragma once\n#define GREETING \"Hi there\"\n");
        h.close();
        QCOMPARE(run(BuildManager::Action::Build).succeeded, 1); // dependency from the .d file
    }
    void errorsAreReported()
    {
        const QString src = m_sln.startup()->sourceFiles().first();
        QFile f(src);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray good = f.readAll();
        f.close();
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write(good + "\nint broken() { return undeclared_thing; }\n");
        f.close();
        QVector<Diagnostic> diags;
        const auto s = run(BuildManager::Action::Build, nullptr, &diags);
        QVERIFY(!s.ok());
        QCOMPARE(s.failed, 1);
        QVERIFY(s.errors >= 1);
        bool found = false;
        for (const Diagnostic &d : diags)
            found |= d.severity == Diagnostic::Severity::Error && d.message.contains(QStringLiteral("undeclared_thing"))
                     && QFileInfo(d.file) == QFileInfo(src);
        QVERIFY(found);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write(good);
        f.close();
    }
    void flagChangeForcesRebuild()
    {
        QVERIFY(run(BuildManager::Action::Build).ok());
        Settings::set(QStringLiteral("build/extraFlags"), QStringLiteral("-DNOVA_TEST_FLAG=1"));
        const auto s = run(BuildManager::Action::Build);
        Settings::set(QStringLiteral("build/extraFlags"), QString());
        QCOMPARE(s.succeeded, 1);
    }
    void clean()
    {
        const QString exe = m_sln.startup()->targetPath(m_sln.directory(), QStringLiteral("Debug"), QStringLiteral("x64"));
        QVERIFY(QFileInfo::exists(exe));
        QVERIFY(run(BuildManager::Action::Clean).ok());
        QVERIFY(!QFileInfo::exists(exe));
    }
};

QTEST_GUILESS_MAIN(TestBuildManager)
#include "tst_buildmanager.moc"
