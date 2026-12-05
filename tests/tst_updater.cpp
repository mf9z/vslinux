// The self-updater against a local "GitHub": a bare repository plays origin,
// a clone plays the install's source checkout, and a second clone pushes new
// commits. The build/install steps are stand-ins, so this runs in a second.
#include "core/Updater.h"

#include <QDir>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

namespace {

bool run(const QString &dir, QStringList args)
{
    QProcess p;
    p.setWorkingDirectory(dir);
    args = QStringList{QStringLiteral("-c"), QStringLiteral("user.name=test"), QStringLiteral("-c"),
                       QStringLiteral("user.email=test@example.com"), QStringLiteral("-c"),
                       QStringLiteral("init.defaultBranch=main")} + args;
    p.start(QStringLiteral("git"), args);
    return p.waitForFinished(20000) && p.exitCode() == 0;
}

QString head(const QString &dir)
{
    QProcess p;
    p.start(QStringLiteral("git"), {QStringLiteral("-C"), dir, QStringLiteral("rev-parse"), QStringLiteral("HEAD")});
    p.waitForFinished();
    return QString::fromLatin1(p.readAllStandardOutput()).trimmed();
}

bool commit(const QString &dir, const QString &file)
{
    QFile f(dir + u'/' + file);
    if (!f.open(QIODevice::WriteOnly))
        return false;
    f.write("change\n");
    f.close();
    return run(dir, {QStringLiteral("add"), file}) && run(dir, {QStringLiteral("commit"), QStringLiteral("-qm"), file})
           && run(dir, {QStringLiteral("push"), QStringLiteral("-q"), QStringLiteral("origin"), QStringLiteral("main")});
}

bool waitFor(Updater &u, Updater::State s, int ms = 20000)
{
    return QTest::qWaitFor([&] { return u.state() == s; }, ms);
}

} // namespace

class TestUpdater : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase()
    {
        if (QStandardPaths::findExecutable(QStringLiteral("git")).isEmpty())
            QSKIP("git not installed");
        QVERIFY(m_dir.isValid());
        const QString d = m_dir.path();
        QVERIFY(run(d, {QStringLiteral("init"), QStringLiteral("-q"), QStringLiteral("--bare"), QStringLiteral("origin.git")}));
        QVERIFY(run(d, {QStringLiteral("clone"), QStringLiteral("-q"), QStringLiteral("origin.git"), QStringLiteral("dev")}));
        QVERIFY(commit(d + QStringLiteral("/dev"), QStringLiteral("a.txt")));
        QVERIFY(run(d, {QStringLiteral("clone"), QStringLiteral("-q"), QStringLiteral("origin.git"), QStringLiteral("src")}));
    }

    void upToDate()
    {
        Updater u(config());
        u.check(false);
        QVERIFY(waitFor(u, Updater::State::UpToDate));
        QCOMPARE(u.pendingCommits(), 0);
    }

    void newCommitsAreFetchedBuiltAndReady()
    {
        const QString d = m_dir.path();
        QVERIFY(commit(d + QStringLiteral("/dev"), QStringLiteral("b.txt")));
        QVERIFY(commit(d + QStringLiteral("/dev"), QStringLiteral("c.txt")));

        Updater u(config());
        u.check(false);
        QVERIFY(waitFor(u, Updater::State::Available));
        QCOMPARE(u.pendingCommits(), 2);
        QVERIFY(!QFile::exists(d + QStringLiteral("/src/c.txt"))); // checking doesn't change anything

        u.install();
        QVERIFY(waitFor(u, Updater::State::Ready));
        QCOMPARE(head(d + QStringLiteral("/src")), head(d + QStringLiteral("/dev")));
        QVERIFY(QFile::exists(d + QStringLiteral("/src/c.txt")));
        QVERIFY(QFile::exists(d + QStringLiteral("/built"))); // the build step ran
        QVERIFY(m_actionRan);
    }

    void autoInstall()
    {
        const QString d = m_dir.path();
        QVERIFY(commit(d + QStringLiteral("/dev"), QStringLiteral("d.txt")));
        Updater u(config());
        u.check(true); // check and install in one go
        QVERIFY(waitFor(u, Updater::State::Ready));
        QCOMPARE(head(d + QStringLiteral("/src")), head(d + QStringLiteral("/dev")));
    }

    void staleBinaryCountsAsAnUpdate()
    {
        // The checkout is current, but the running binary is from an older commit.
        Updater::Config c = config();
        c.runningCommit = QStringLiteral("0123456789abcdef0123456789abcdef01234567");
        Updater u(c);
        u.check(false);
        QVERIFY(waitFor(u, Updater::State::Available));
        QCOMPARE(u.pendingCommits(), 0);
    }

    void failingBuildReportsFailed()
    {
        const QString d = m_dir.path();
        QVERIFY(commit(d + QStringLiteral("/dev"), QStringLiteral("e.txt")));
        Updater::Config c = config();
        c.installSteps = {{{QStringLiteral("sh"), QStringLiteral("-c"), QStringLiteral("echo boom; exit 3")}, {}, QStringLiteral("Building")}};
        Updater u(c);
        QStringList log;
        connect(&u, &Updater::output, this, [&log](const QString &t) { log << t; });
        u.check(true);
        QVERIFY(waitFor(u, Updater::State::Failed));
        QVERIFY(u.error().contains(QStringLiteral("code 3")));
        QVERIFY(log.join(u'\n').contains(QStringLiteral("boom")));
    }

private:
    Updater::Config config()
    {
        Updater::Config c;
        c.sourceDir = m_dir.path() + QStringLiteral("/src");
        c.runningCommit = head(c.sourceDir);
        c.installSteps = {
            {{QStringLiteral("sh"), QStringLiteral("-c"), QStringLiteral("touch ../built")}, {}, QStringLiteral("Building")},
            {{}, [this](QString *) { m_actionRan = true; return true; }, QStringLiteral("Installing")},
        };
        return c;
    }

    QTemporaryDir m_dir;
    bool m_actionRan = false;
};

QTEST_MAIN(TestUpdater)
#include "tst_updater.moc"
