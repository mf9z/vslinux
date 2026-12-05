#include "debug/BreakpointStore.h"

#include <QSignalSpy>
#include <QTest>

class TestBreakpoints : public QObject
{
    Q_OBJECT
private slots:
    void init() { BreakpointStore::instance().clear(); }
    void toggleAndQuery()
    {
        BreakpointStore &bs = BreakpointStore::instance();
        QSignalSpy spy(&bs, &BreakpointStore::changed);
        bs.toggle(QStringLiteral("/a.cpp"), 10);
        QVERIFY(bs.has(QStringLiteral("/a.cpp"), 10));
        QVERIFY(bs.isEnabled(QStringLiteral("/a.cpp"), 10));
        QCOMPARE(spy.count(), 1);
        bs.setEnabled(QStringLiteral("/a.cpp"), 10, false);
        QVERIFY(!bs.isEnabled(QStringLiteral("/a.cpp"), 10));
        bs.toggle(QStringLiteral("/a.cpp"), 10);
        QVERIFY(!bs.has(QStringLiteral("/a.cpp"), 10));
    }
    void serializeRoundTrip()
    {
        BreakpointStore &bs = BreakpointStore::instance();
        bs.add(QStringLiteral("/p/main.cpp"), 3);
        bs.add(QStringLiteral("/p/main.cpp"), 7);
        bs.add(QStringLiteral("/p/x|y.cpp"), 1); // separator inside the path
        bs.setEnabled(QStringLiteral("/p/main.cpp"), 7, false);
        const QStringList data = bs.serialize();
        bs.clear();
        QVERIFY(bs.all().isEmpty());
        bs.deserialize(data);
        QCOMPARE(bs.all().size(), 3);
        QVERIFY(bs.isEnabled(QStringLiteral("/p/main.cpp"), 3));
        QVERIFY(!bs.isEnabled(QStringLiteral("/p/main.cpp"), 7));
        QVERIFY(bs.has(QStringLiteral("/p/x|y.cpp"), 1));
    }
    void replaceLinesFollowsEdits()
    {
        BreakpointStore &bs = BreakpointStore::instance();
        bs.add(QStringLiteral("/f.cpp"), 5);
        bs.replaceLines(QStringLiteral("/f.cpp"), {6, 9});
        QCOMPARE(bs.forFile(QStringLiteral("/f.cpp")).size(), 2);
        QVERIFY(bs.has(QStringLiteral("/f.cpp"), 6));
        QVERIFY(!bs.has(QStringLiteral("/f.cpp"), 5));
    }
};

QTEST_GUILESS_MAIN(TestBreakpoints)
#include "tst_breakpoints.moc"
