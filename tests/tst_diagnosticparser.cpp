#include "build/DiagnosticParser.h"

#include <QTest>

class TestDiagnosticParser : public QObject
{
    Q_OBJECT
private slots:
    void error()
    {
        const auto d = DiagnosticParser::parseLine(
            QStringLiteral("/tmp/p/main.cpp:5:10: error: 'foo' was not declared in this scope"));
        QVERIFY(d.has_value());
        QCOMPARE(d->severity, Diagnostic::Severity::Error);
        QCOMPARE(d->file, QStringLiteral("/tmp/p/main.cpp"));
        QCOMPARE(d->line, 5);
        QCOMPARE(d->column, 10);
        QCOMPARE(d->message, QStringLiteral("'foo' was not declared in this scope"));
    }
    void warningWithFlag()
    {
        const auto d = DiagnosticParser::parseLine(
            QStringLiteral("main.cpp:3:9: warning: unused variable 'x' [-Wunused-variable]"), QStringLiteral("/src"));
        QVERIFY(d.has_value());
        QCOMPARE(d->severity, Diagnostic::Severity::Warning);
        QCOMPARE(d->file, QStringLiteral("/src/main.cpp"));
        QCOMPARE(d->code, QStringLiteral("-Wunused-variable"));
        QCOMPARE(d->message, QStringLiteral("unused variable 'x'"));
    }
    void stdinName()
    {
        const auto d = DiagnosticParser::parseLine(QStringLiteral("<stdin>:1:1: error: expected unqualified-id"), {},
                                                   QStringLiteral("/a/b.cpp"));
        QVERIFY(d.has_value());
        QCOMPARE(d->file, QStringLiteral("/a/b.cpp"));
    }
    void note()
    {
        const auto d = DiagnosticParser::parseLine(QStringLiteral("x.h:2:5: note: declared here"));
        QVERIFY(d.has_value());
        QCOMPARE(d->severity, Diagnostic::Severity::Note);
    }
    void undefinedReference()
    {
        const auto d = DiagnosticParser::parseLine(
            QStringLiteral("/usr/bin/ld: main.o: in function `main': main.cpp:(.text+0x9): undefined reference to `bar()'"));
        QVERIFY(d.has_value());
        QCOMPARE(d->severity, Diagnostic::Severity::Error);
        QVERIFY(d->message.contains(QStringLiteral("bar()")));
    }
    void plainLinesIgnored()
    {
        QVERIFY(!DiagnosticParser::parseLine(QStringLiteral("In file included from main.cpp:1:")).has_value());
        QVERIFY(!DiagnosticParser::parseLine(QStringLiteral("    5 |     foo();")).has_value());
        QVERIFY(!DiagnosticParser::parseLine(QString()).has_value());
    }
    void ansi()
    {
        QCOMPARE(DiagnosticParser::stripAnsi(QStringLiteral("\x1b[01;31merror\x1b[m: x")), QStringLiteral("error: x"));
    }
};

QTEST_GUILESS_MAIN(TestDiagnosticParser)
#include "tst_diagnosticparser.moc"
