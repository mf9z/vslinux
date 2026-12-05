#include "project/ProjectTemplates.h"
#include "project/Solution.h"

#include <QTemporaryDir>
#include <QTest>

class TestSolution : public QObject
{
    Q_OBJECT
private slots:
    void createFromTemplateAndReload()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const ProjectTemplate *t = ProjectTemplates::find(QStringLiteral("console-cpp"));
        QVERIFY(t);
        QString err;
        const QString sln = ProjectTemplates::create(*t, QStringLiteral("App"), dir.path(), QStringLiteral("Sln"), false, &err);
        QVERIFY2(!sln.isEmpty(), qPrintable(err));
        Solution s;
        QVERIFY2(s.load(sln, &err), qPrintable(err));
        QCOMPARE(s.name, QStringLiteral("Sln"));
        QCOMPARE(s.projects().size(), size_t(1));
        Project *p = s.startup();
        QVERIFY(p);
        QCOMPARE(p->name, QStringLiteral("App"));
        QCOMPARE(p->sourceFiles().size(), 1);
        QVERIFY(QFileInfo::exists(p->sourceFiles().first()));
        QVERIFY(p->configurations.contains(QStringLiteral("Debug")));
        QVERIFY(p->configurations.contains(QStringLiteral("Release")));
    }
    void projectRoundTrip()
    {
        QTemporaryDir dir;
        Project p;
        p.name = QStringLiteral("Lib");
        p.filePath = dir.filePath(QStringLiteral("Lib/Lib.nproj"));
        QDir().mkpath(dir.filePath(QStringLiteral("Lib")));
        p.type = Project::Type::StaticLibrary;
        p.files = {{QStringLiteral("a.cpp"), QStringLiteral("Source Files")}, {QStringLiteral("a.h"), QStringLiteral("Header Files")}};
        p.includeDirs = {QStringLiteral("include")};
        p.libraries = {QStringLiteral("m")};
        p.ensureDefaultConfigurations();
        p.configurations[QStringLiteral("Release")].sanitizers = true;
        QString err;
        QVERIFY2(p.save(&err), qPrintable(err));
        Project q;
        QVERIFY2(q.load(p.filePath, &err), qPrintable(err));
        QCOMPARE(q.type, Project::Type::StaticLibrary);
        QCOMPARE(q.files.size(), 2);
        QCOMPARE(q.includeDirs, p.includeDirs);
        QCOMPARE(q.libraries, p.libraries);
        QVERIFY(q.configurations.value(QStringLiteral("Release")).sanitizers);
        QCOMPARE(q.sourceFiles().size(), 1); // headers are not compiled
    }
    void macrosAndTargets()
    {
        Project p;
        p.name = QStringLiteral("Tool");
        p.filePath = QStringLiteral("/w/Tool/Tool.nproj");
        QCOMPARE(p.expand(QStringLiteral("$(SolutionDir)bin/$(Configuration)/$(Platform)/$(ProjectName)"), QStringLiteral("/w/"),
                          QStringLiteral("Debug"), QStringLiteral("x64")),
                 QStringLiteral("/w/bin/Debug/x64/Tool"));
        QVERIFY(p.targetPath(QStringLiteral("/w/"), QStringLiteral("Debug"), QStringLiteral("x64")).endsWith(QStringLiteral("/Tool")));
        p.type = Project::Type::StaticLibrary;
        QVERIFY(p.targetPath(QStringLiteral("/w/"), QStringLiteral("Debug"), QStringLiteral("x64")).endsWith(QStringLiteral("libTool.a")));
        p.type = Project::Type::SharedLibrary;
        QVERIFY(p.targetPath(QStringLiteral("/w/"), QStringLiteral("Debug"), QStringLiteral("x64")).endsWith(QStringLiteral("libTool.so")));
    }
    void buildOrderRespectsDependencies()
    {
        Solution s;
        auto mk = [&](const QString &name, QStringList deps) {
            auto p = std::make_unique<Project>();
            p->name = name;
            p->filePath = QStringLiteral("/x/") + name + QStringLiteral("/") + name + QStringLiteral(".nproj");
            p->dependencies = deps;
            s.addProject(std::move(p));
        };
        mk(QStringLiteral("App"), {QStringLiteral("Core"), QStringLiteral("Util")});
        mk(QStringLiteral("Util"), {QStringLiteral("Core")});
        mk(QStringLiteral("Core"), {});
        const QVector<Project *> order = s.buildOrder();
        QCOMPARE(order.size(), 3);
        QCOMPARE(order[0]->name, QStringLiteral("Core"));
        QCOMPARE(order[1]->name, QStringLiteral("Util"));
        QCOMPARE(order[2]->name, QStringLiteral("App"));
        // Building just App pulls in its dependencies first.
        const QVector<Project *> sub = s.buildOrder({s.project(QStringLiteral("App"))});
        QCOMPARE(sub.size(), 3);
        QCOMPARE(sub.last()->name, QStringLiteral("App"));
    }
    void filters()
    {
        QCOMPARE(Project::filterForFile(QStringLiteral("a.cpp")), QStringLiteral("Source Files"));
        QCOMPARE(Project::filterForFile(QStringLiteral("a.hpp")), QStringLiteral("Header Files"));
        QVERIFY(Project::isCompilable(QStringLiteral("x.c")));
        QVERIFY(!Project::isCompilable(QStringLiteral("x.h")));
        QVERIFY(Project::isHeader(QStringLiteral("x.hh")));
    }
};

QTEST_GUILESS_MAIN(TestSolution)
#include "tst_solution.moc"
