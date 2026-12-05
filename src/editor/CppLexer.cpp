#include "CppLexer.h"

#include <QSet>
#include <QStringList>

namespace CppLexer {

namespace {

const QSet<QString> &keywordSet()
{
    static const QSet<QString> s = {
        QStringLiteral("alignas"), QStringLiteral("alignof"), QStringLiteral("asm"), QStringLiteral("auto"),
        QStringLiteral("bool"), QStringLiteral("char"), QStringLiteral("char8_t"), QStringLiteral("char16_t"),
        QStringLiteral("char32_t"), QStringLiteral("class"), QStringLiteral("concept"), QStringLiteral("const"),
        QStringLiteral("consteval"), QStringLiteral("constexpr"), QStringLiteral("constinit"),
        QStringLiteral("const_cast"), QStringLiteral("decltype"), QStringLiteral("delete"), QStringLiteral("double"),
        QStringLiteral("dynamic_cast"), QStringLiteral("enum"), QStringLiteral("explicit"), QStringLiteral("export"),
        QStringLiteral("extern"), QStringLiteral("false"), QStringLiteral("float"), QStringLiteral("friend"),
        QStringLiteral("inline"), QStringLiteral("int"), QStringLiteral("long"), QStringLiteral("mutable"),
        QStringLiteral("namespace"), QStringLiteral("new"), QStringLiteral("noexcept"), QStringLiteral("nullptr"),
        QStringLiteral("operator"), QStringLiteral("override"), QStringLiteral("final"), QStringLiteral("private"),
        QStringLiteral("protected"), QStringLiteral("public"), QStringLiteral("register"),
        QStringLiteral("reinterpret_cast"), QStringLiteral("requires"), QStringLiteral("restrict"),
        QStringLiteral("short"), QStringLiteral("signed"), QStringLiteral("sizeof"), QStringLiteral("static"),
        QStringLiteral("static_assert"), QStringLiteral("static_cast"), QStringLiteral("struct"),
        QStringLiteral("template"), QStringLiteral("this"), QStringLiteral("thread_local"), QStringLiteral("true"),
        QStringLiteral("typedef"), QStringLiteral("typeid"), QStringLiteral("typename"), QStringLiteral("union"),
        QStringLiteral("unsigned"), QStringLiteral("using"), QStringLiteral("virtual"), QStringLiteral("void"),
        QStringLiteral("volatile"), QStringLiteral("wchar_t"), QStringLiteral("_Bool"), QStringLiteral("_Complex"),
        QStringLiteral("_Atomic"), QStringLiteral("_Noreturn"), QStringLiteral("_Static_assert"),
        QStringLiteral("_Thread_local"), QStringLiteral("_Generic"), QStringLiteral("_Alignas"),
        QStringLiteral("NULL"),
    };
    return s;
}

const QSet<QString> &controlSet()
{
    static const QSet<QString> s = {
        QStringLiteral("if"), QStringLiteral("else"), QStringLiteral("for"), QStringLiteral("while"),
        QStringLiteral("do"), QStringLiteral("switch"), QStringLiteral("case"), QStringLiteral("default"),
        QStringLiteral("break"), QStringLiteral("continue"), QStringLiteral("return"), QStringLiteral("goto"),
        QStringLiteral("try"), QStringLiteral("catch"), QStringLiteral("throw"), QStringLiteral("co_await"),
        QStringLiteral("co_return"), QStringLiteral("co_yield"),
    };
    return s;
}

const QSet<QString> &typeSet()
{
    static const QSet<QString> s = {
        QStringLiteral("string"), QStringLiteral("wstring"), QStringLiteral("string_view"), QStringLiteral("vector"),
        QStringLiteral("map"), QStringLiteral("unordered_map"), QStringLiteral("set"), QStringLiteral("unordered_set"),
        QStringLiteral("multimap"), QStringLiteral("multiset"), QStringLiteral("list"), QStringLiteral("forward_list"),
        QStringLiteral("deque"), QStringLiteral("array"), QStringLiteral("pair"), QStringLiteral("tuple"),
        QStringLiteral("optional"), QStringLiteral("variant"), QStringLiteral("any"), QStringLiteral("span"),
        QStringLiteral("unique_ptr"), QStringLiteral("shared_ptr"), QStringLiteral("weak_ptr"),
        QStringLiteral("function"), QStringLiteral("thread"), QStringLiteral("mutex"), QStringLiteral("atomic"),
        QStringLiteral("ostream"), QStringLiteral("istream"), QStringLiteral("iostream"), QStringLiteral("fstream"),
        QStringLiteral("ifstream"), QStringLiteral("ofstream"), QStringLiteral("stringstream"),
        QStringLiteral("ostringstream"), QStringLiteral("istringstream"), QStringLiteral("size_t"),
        QStringLiteral("ptrdiff_t"), QStringLiteral("int8_t"), QStringLiteral("int16_t"), QStringLiteral("int32_t"),
        QStringLiteral("int64_t"), QStringLiteral("uint8_t"), QStringLiteral("uint16_t"), QStringLiteral("uint32_t"),
        QStringLiteral("uint64_t"), QStringLiteral("intptr_t"), QStringLiteral("uintptr_t"), QStringLiteral("FILE"),
        QStringLiteral("queue"), QStringLiteral("priority_queue"), QStringLiteral("stack"), QStringLiteral("bitset"),
        QStringLiteral("chrono"), QStringLiteral("exception"), QStringLiteral("runtime_error"),
        QStringLiteral("logic_error"), QStringLiteral("initializer_list"), QStringLiteral("ssize_t"),
        QStringLiteral("time_t"), QStringLiteral("va_list"), QStringLiteral("nullptr_t"), QStringLiteral("byte"),
    };
    return s;
}

inline bool isIdentStart(QChar c) { return c.isLetter() || c == u'_' || c.unicode() > 127; }
inline bool isIdentChar(QChar c) { return c.isLetterOrNumber() || c == u'_' || c.unicode() > 127; }

bool isOperatorChar(QChar c)
{
    switch (c.unicode()) {
    case '+': case '-': case '*': case '/': case '%': case '=': case '<': case '>': case '!':
    case '&': case '|': case '^': case '~': case '?': case ':': case ',': case ';': case '.':
    case '(': case ')': case '[': case ']': case '{': case '}':
        return true;
    default:
        return false;
    }
}

} // namespace

// MAX_SIZE, NOVA_DEBUG: no lowercase letters (allocation-free toUpper() check).
static bool isAllCaps(QStringView w)
{
    for (QChar c : w)
        if (c.isLower())
            return false;
    return true;
}

// Views into the static word sets, so lookups need no temporary QString:
// this runs for every identifier the highlighter sees.
template <const QSet<QString> &(*Words)()>
const QSet<QStringView> &viewSet()
{
    static const QSet<QStringView> v = [] {
        QSet<QStringView> out;
        out.reserve(Words().size());
        for (const QString &w : Words())
            out.insert(QStringView(w));
        return out;
    }();
    return v;
}

bool isKeyword(QStringView w) { return viewSet<keywordSet>().contains(w); }
bool isControlKeyword(QStringView w) { return viewSet<controlSet>().contains(w); }
bool isKnownType(QStringView w) { return viewSet<typeSet>().contains(w); }

const QStringList &keywords()
{
    static const QStringList l = [] {
        QStringList out = QStringList(keywordSet().begin(), keywordSet().end());
        out += QStringList(controlSet().begin(), controlSet().end());
        out.sort();
        return out;
    }();
    return l;
}

const QStringList &standardIdentifiers()
{
    static const QStringList l = [] {
        QStringList out = QStringList(typeSet().begin(), typeSet().end());
        out += {QStringLiteral("std"), QStringLiteral("cout"), QStringLiteral("cin"), QStringLiteral("cerr"),
                QStringLiteral("endl"), QStringLiteral("printf"), QStringLiteral("scanf"), QStringLiteral("puts"),
                QStringLiteral("malloc"), QStringLiteral("free"), QStringLiteral("memcpy"), QStringLiteral("memset"),
                QStringLiteral("strlen"), QStringLiteral("strcmp"), QStringLiteral("make_unique"),
                QStringLiteral("make_shared"), QStringLiteral("move"), QStringLiteral("forward"),
                QStringLiteral("push_back"), QStringLiteral("emplace_back"), QStringLiteral("size"),
                QStringLiteral("begin"), QStringLiteral("end"), QStringLiteral("sort"), QStringLiteral("find"),
                QStringLiteral("include"), QStringLiteral("define"), QStringLiteral("ifdef"), QStringLiteral("ifndef"),
                QStringLiteral("endif"), QStringLiteral("pragma"), QStringLiteral("getline"),
                QStringLiteral("to_string"), QStringLiteral("stoi"), QStringLiteral("main")};
        out.sort();
        return out;
    }();
    return l;
}

LineResult lexLine(QStringView s, int state, QString *rawDelimiter)
{
    LineResult r;
    r.spans.reserve(16);
    const int n = int(s.size());
    int i = 0;

    auto push = [&r](int start, int len, Token t) {
        if (len > 0)
            r.spans.append({start, len, t});
    };

    // Lexes a quoted literal body from i (after the opening quote); returns end index.
    auto lexQuoted = [&](int from, QChar quote, Token tok, bool *closed) {
        int j = from;
        int segStart = from;
        *closed = false;
        while (j < n) {
            const QChar c = s.at(j);
            if (c == u'\\') {
                push(segStart, j - segStart, tok);
                const int escLen = (j + 1 < n) ? 2 : 1;
                push(j, escLen, Token::Escape);
                j += escLen;
                segStart = j;
                continue;
            }
            if (c == quote) {
                push(segStart, j + 1 - segStart, tok);
                *closed = true;
                return j + 1;
            }
            ++j;
        }
        push(segStart, j - segStart, tok);
        return j;
    };

    // Continue multi-line constructs.
    if (state == InBlockComment || state == InDocComment) {
        const Token t = state == InDocComment ? Token::DocComment : Token::Comment;
        const int end = int(s.indexOf(u"*/"));
        if (end < 0) {
            push(0, n, t);
            r.endState = state;
            return r;
        }
        push(0, end + 2, t);
        i = end + 2;
        state = Normal;
    } else if (state == InString) {
        bool closed;
        i = lexQuoted(0, u'"', Token::String, &closed);
        if (!closed && n > 0 && s.at(n - 1) == u'\\') {
            r.endState = InString;
            return r;
        }
        state = Normal;
    } else if (state == InRawString) {
        const QString close = u')' + (rawDelimiter ? *rawDelimiter : QString()) + u'"';
        const int end = int(s.indexOf(close));
        if (end < 0) {
            push(0, n, Token::String);
            r.endState = InRawString;
            return r;
        }
        push(0, end + int(close.size()), Token::String);
        i = end + int(close.size());
        state = Normal;
    } else if (state == InPreprocessor) {
        push(0, n, Token::Preprocessor);
        r.endState = (n > 0 && s.at(n - 1) == u'\\') ? InPreprocessor : Normal;
        return r;
    }

    // Preprocessor directive at line start.
    {
        int j = i;
        while (j < n && s.at(j).isSpace())
            ++j;
        if (i == 0 && j < n && s.at(j) == u'#') {
            int k = j + 1;
            while (k < n && s.at(k).isSpace())
                ++k;
            const int wordStart = k;
            while (k < n && isIdentChar(s.at(k)))
                ++k;
            const QStringView directive = s.mid(wordStart, k - wordStart);
            push(j, k - j, Token::Preprocessor);
            i = k;
            if (directive == u"include" || directive == u"include_next" || directive == u"import") {
                while (i < n && s.at(i).isSpace())
                    ++i;
                if (i < n && (s.at(i) == u'<' || s.at(i) == u'"')) {
                    const QChar close = s.at(i) == u'<' ? u'>' : u'"';
                    int e = int(s.indexOf(close, i + 1));
                    e = e < 0 ? n : e + 1;
                    push(i, e - i, Token::IncludePath);
                    i = e;
                }
            } else if (directive == u"define" || directive == u"undef" || directive == u"ifdef"
                       || directive == u"ifndef") {
                while (i < n && s.at(i).isSpace())
                    ++i;
                const int ms = i;
                while (i < n && isIdentChar(s.at(i)))
                    ++i;
                push(ms, i - ms, Token::Macro);
            } else if (directive == u"pragma" || directive == u"error" || directive == u"warning"
                       || directive == u"line") {
                push(i, n - i, Token::Preprocessor);
                i = n;
            }
            if (n > 0 && s.at(n - 1) == u'\\' && directive != u"define")
                r.endState = InPreprocessor;
        }
    }

    Token prevWordToken = Token::Plain;
    QStringView prevWord;
    while (i < n) {
        const QChar c = s.at(i);
        if (c.isSpace()) {
            ++i;
            continue;
        }
        // Comments
        if (c == u'/' && i + 1 < n) {
            const QChar d = s.at(i + 1);
            if (d == u'/') {
                const bool doc = i + 2 < n && (s.at(i + 2) == u'/' || s.at(i + 2) == u'!');
                push(i, n - i, doc ? Token::DocComment : Token::Comment);
                r.endState = (s.at(n - 1) == u'\\') ? r.endState : r.endState;
                return r;
            }
            if (d == u'*') {
                const bool doc = i + 2 < n && (s.at(i + 2) == u'*' || s.at(i + 2) == u'!')
                                 && !(i + 3 < n && s.at(i + 2) == u'*' && s.at(i + 3) == u'/');
                const Token t = doc ? Token::DocComment : Token::Comment;
                const int end = int(s.indexOf(u"*/", i + 2));
                if (end < 0) {
                    push(i, n - i, t);
                    r.endState = doc ? InDocComment : InBlockComment;
                    return r;
                }
                push(i, end + 2 - i, t);
                i = end + 2;
                continue;
            }
        }
        // Raw string literal: R"delim(...)delim" (with optional encoding prefix)
        if ((c == u'R' || ((c == u'u' || c == u'U' || c == u'L') && i + 1 < n && s.at(i + 1) == u'R')
             || (c == u'u' && i + 2 < n && s.at(i + 1) == u'8' && s.at(i + 2) == u'R'))) {
            int k = i;
            while (k < n && s.at(k) != u'R')
                ++k;
            if (k + 1 < n && s.at(k + 1) == u'"') {
                const int open = int(s.indexOf(u'(', k + 2));
                if (open > 0) {
                    const QString delim = s.mid(k + 2, open - k - 2).toString();
                    const QString close = u')' + delim + u'"';
                    const int end = int(s.indexOf(close, open + 1));
                    if (end < 0) {
                        push(i, n - i, Token::String);
                        if (rawDelimiter)
                            *rawDelimiter = delim;
                        r.endState = InRawString;
                        return r;
                    }
                    push(i, end + int(close.size()) - i, Token::String);
                    i = end + int(close.size());
                    continue;
                }
            }
        }
        // String / char literals (with prefixes L u U u8)
        if (c == u'"' || c == u'\'') {
            bool closed;
            const Token t = c == u'"' ? Token::String : Token::Char;
            push(i, 1, t);
            i = lexQuoted(i + 1, c, t, &closed);
            if (!closed && c == u'"' && n > 0 && s.at(n - 1) == u'\\') {
                r.endState = InString;
                return r;
            }
            continue;
        }
        // Numbers
        if (c.isDigit() || (c == u'.' && i + 1 < n && s.at(i + 1).isDigit())) {
            const int start = i;
            ++i;
            while (i < n) {
                const QChar d = s.at(i);
                if (d.isLetterOrNumber() || d == u'.' || d == u'\''
                    || ((d == u'+' || d == u'-') && (s.at(i - 1) == u'e' || s.at(i - 1) == u'E'
                                                     || s.at(i - 1) == u'p' || s.at(i - 1) == u'P')))
                    ++i;
                else
                    break;
            }
            push(start, i - start, Token::Number);
            continue;
        }
        // Identifiers / keywords
        if (isIdentStart(c)) {
            const int start = i;
            while (i < n && isIdentChar(s.at(i)))
                ++i;
            const QStringView word = s.mid(start, i - start);
            // String prefix (L"...", u8"...")
            if (i < n && (s.at(i) == u'"' || s.at(i) == u'\'')
                && (word == u"L" || word == u"u" || word == u"U" || word == u"u8")) {
                push(start, i - start, Token::String);
                continue;
            }
            Token t = Token::Plain;
            const QStringView w = word;
            if (isControlKeyword(w)) {
                t = Token::Control;
            } else if (isKeyword(w)) {
                t = Token::Keyword;
            } else {
                int k = i;
                while (k < n && s.at(k) == u' ')
                    ++k;
                const bool call = k < n && s.at(k) == u'(';
                const bool scope = k + 1 < n && s.at(k) == u':' && s.at(k + 1) == u':';
                const bool templ = k < n && s.at(k) == u'<' && (isKnownType(w) || (w.at(0).isUpper()));
                if (prevWordToken == Token::Keyword
                    && (prevWord == u"class" || prevWord == u"struct" || prevWord == u"enum"
                        || prevWord == u"union" || prevWord == u"typename"))
                    t = Token::Type;
                else if (prevWordToken == Token::Keyword && prevWord == u"namespace")
                    t = Token::Namespace;
                else if (scope)
                    t = (w == u"std" || !w.at(0).isUpper()) ? Token::Namespace : Token::Type;
                else if (call)
                    t = Token::Function;
                else if (isKnownType(w) || templ)
                    t = Token::Type;
                else if (w.size() > 1 && !w.at(0).isDigit() && isAllCaps(w))
                    t = Token::Macro;
            }
            push(start, i - start, t);
            prevWord = word;
            prevWordToken = t;
            continue;
        }
        if (isOperatorChar(c)) {
            if (c == u'{') {
                if (r.firstOpenBrace < 0 && r.braceDelta >= 0)
                    r.firstOpenBrace = i;
                r.braceDelta++;
                push(i, 1, Token::Plain);
            } else if (c == u'}') {
                r.braceDelta--;
                push(i, 1, Token::Plain);
            } else if (c == u'(' || c == u')' || c == u'[' || c == u']' || c == u';' || c == u',') {
                push(i, 1, Token::Plain);
            } else {
                push(i, 1, Token::Operator);
            }
            ++i;
            continue;
        }
        ++i;
    }
    if (r.endState == Normal && state == Normal && n > 0 && r.endState != InPreprocessor) {
        // nothing
    }
    return r;
}

} // namespace CppLexer
