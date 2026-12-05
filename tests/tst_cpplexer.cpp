#include "editor/CppLexer.h"

#include <QTest>

using namespace CppLexer;

namespace {
Token tokenAt(const LineResult &r, int pos)
{
    for (const Span &s : r.spans)
        if (pos >= s.start && pos < s.start + s.length)
            return s.token;
    return Token::Plain;
}
} // namespace

class TestCppLexer : public QObject
{
    Q_OBJECT
private slots:
    void keywordsAndTypes()
    {
        const QString line = QStringLiteral("const int x = 42; return x;");
        const LineResult r = lexLine(line, Normal);
        QCOMPARE(tokenAt(r, 0), Token::Keyword);                      // const
        QCOMPARE(tokenAt(r, line.indexOf(u"42")), Token::Number);     // 42
        QCOMPARE(tokenAt(r, line.indexOf(u"return")), Token::Control); // return
        QCOMPARE(r.endState, int(Normal));
    }
    void strings()
    {
        const QString line = QStringLiteral(R"(auto s = "a\nb"; char c = 'x';)");
        const LineResult r = lexLine(line, Normal);
        QCOMPARE(tokenAt(r, line.indexOf(u'"')), Token::String);
        QCOMPARE(tokenAt(r, line.indexOf(u"\\n")), Token::Escape);
        QCOMPARE(tokenAt(r, line.indexOf(u"'x'")), Token::Char);
    }
    void blockCommentCarriesState()
    {
        LineResult r = lexLine(u"int a; /* start", Normal);
        QCOMPARE(r.endState, int(InBlockComment));
        r = lexLine(u"still comment */ int b;", InBlockComment);
        QCOMPARE(tokenAt(r, 0), Token::Comment);
        QCOMPARE(r.endState, int(Normal));
        QCOMPARE(tokenAt(r, 17), Token::Keyword); // int
    }
    void lineCommentAndDoc()
    {
        LineResult r = lexLine(u"x = 1; // note {", Normal);
        QCOMPARE(tokenAt(r, 8), Token::Comment);
        QCOMPARE(r.braceDelta, 0); // braces in comments don't count
        r = lexLine(u"/// docs", Normal);
        QCOMPARE(tokenAt(r, 0), Token::DocComment);
    }
    void preprocessor()
    {
        const QString line = QStringLiteral("#include <vector>");
        const LineResult r = lexLine(line, Normal);
        QCOMPARE(tokenAt(r, 0), Token::Preprocessor);
        QCOMPARE(tokenAt(r, line.indexOf(u'<') + 1), Token::IncludePath);
    }
    void rawString()
    {
        QString delim;
        LineResult r = lexLine(u"auto s = R\"xy(line one", Normal, &delim);
        QCOMPARE(r.endState, int(InRawString));
        QCOMPARE(delim, QStringLiteral("xy"));
        r = lexLine(u"two )\" still )xy\"; int z;", InRawString, &delim);
        QCOMPARE(r.endState, int(Normal));
        QCOMPARE(tokenAt(r, 0), Token::String);
    }
    void braces()
    {
        const LineResult r = lexLine(u"void f() { if (x) { } {", Normal);
        QCOMPARE(r.braceDelta, 2);
        QCOMPARE(r.firstOpenBrace, 9);
    }
    void functionCall()
    {
        const QString line = QStringLiteral("foo(1); std::vector<int> v;");
        const LineResult r = lexLine(line, Normal);
        QCOMPARE(tokenAt(r, 0), Token::Function);
        QCOMPARE(tokenAt(r, line.indexOf(u"std")), Token::Namespace);
    }
    void lookupTables()
    {
        QVERIFY(isKeyword(u"constexpr"));
        QVERIFY(isControlKeyword(u"while"));
        QVERIFY(!isKeyword(u"banana"));
        QVERIFY(keywords().contains(QStringLiteral("co_await")));
    }
};

QTEST_GUILESS_MAIN(TestCppLexer)
#include "tst_cpplexer.moc"
