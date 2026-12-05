#include "debug/GdbMiParser.h"

#include <QTest>

class TestGdbMiParser : public QObject
{
    Q_OBJECT
private slots:
    void resultRecord()
    {
        const MiRecord r = GdbMiParser::parse(
            QStringLiteral("12^done,bkpt={number=\"1\",type=\"breakpoint\",line=\"5\",fullname=\"/tmp/a b/main.cpp\"}"));
        QCOMPARE(r.kind, MiRecord::Kind::Result);
        QCOMPARE(r.token, 12);
        QCOMPARE(r.cls, QStringLiteral("done"));
        QCOMPARE(r.value(QStringLiteral("bkpt.number")).toString(), QStringLiteral("1"));
        QCOMPARE(r.value(QStringLiteral("bkpt.fullname")).toString(), QStringLiteral("/tmp/a b/main.cpp"));
    }
    void stopped()
    {
        const MiRecord r = GdbMiParser::parse(QStringLiteral(
            "*stopped,reason=\"breakpoint-hit\",disp=\"keep\",bkptno=\"1\",frame={addr=\"0x1149\",func=\"main\",args=[],file=\"main.cpp\",line=\"7\"},thread-id=\"1\""));
        QCOMPARE(r.kind, MiRecord::Kind::ExecAsync);
        QCOMPARE(r.cls, QStringLiteral("stopped"));
        QCOMPARE(r.value(QStringLiteral("reason")).toString(), QStringLiteral("breakpoint-hit"));
        QCOMPARE(r.value(QStringLiteral("frame.line")).toString(), QStringLiteral("7"));
        QCOMPARE(r.value(QStringLiteral("frame.args")).toList().size(), 0);
    }
    void listOfTuples()
    {
        const MiRecord r = GdbMiParser::parse(QStringLiteral(
            "^done,stack=[frame={level=\"0\",func=\"f\"},frame={level=\"1\",func=\"main\"}]"));
        const QVariantList stack = r.value(QStringLiteral("stack")).toList();
        QCOMPARE(stack.size(), 2);
    }
    void variables()
    {
        const MiRecord r = GdbMiParser::parse(QStringLiteral(
            "^done,variables=[{name=\"x\",type=\"int\",value=\"42\"},{name=\"s\",type=\"std::string\",value=\"\\\"hi\\\\n\\\"\"}]"));
        const QVariantList vars = r.value(QStringLiteral("variables")).toList();
        QCOMPARE(vars.size(), 2);
        QCOMPARE(vars[0].toMap().value(QStringLiteral("value")).toString(), QStringLiteral("42"));
        QCOMPARE(vars[1].toMap().value(QStringLiteral("value")).toString(), QStringLiteral("\"hi\\n\""));
    }
    void streams()
    {
        MiRecord r = GdbMiParser::parse(QStringLiteral("~\"GNU gdb 15\\n\""));
        QCOMPARE(r.kind, MiRecord::Kind::Console);
        QCOMPARE(r.text, QStringLiteral("GNU gdb 15\n"));
        r = GdbMiParser::parse(QStringLiteral("(gdb) "));
        QCOMPARE(r.kind, MiRecord::Kind::Prompt);
        r = GdbMiParser::parse(QStringLiteral("=thread-group-added,id=\"i1\""));
        QCOMPARE(r.kind, MiRecord::Kind::NotifyAsync);
    }
    void escapeRoundTrip()
    {
        const QString s = QStringLiteral("a \"quoted\" path\\x");
        const QString e = GdbMiParser::escape(s);
        QCOMPARE(GdbMiParser::unescape(e), s);
    }
};

QTEST_GUILESS_MAIN(TestGdbMiParser)
#include "tst_gdbmiparser.moc"
