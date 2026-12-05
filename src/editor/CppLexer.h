#pragma once

#include <QString>
#include <QStringView>
#include <QVector>

// A small, allocation-light C/C++ lexer that works line by line with a carried
// state, which is exactly what QSyntaxHighlighter needs. No regexes on the hot
// path: keywords are looked up in a perfect-ish static hash.
namespace CppLexer {

enum class Token : quint8 {
    Plain,
    Keyword,
    Control,
    Type,
    Namespace,
    Function,
    String,
    Char,
    Escape,
    Number,
    Comment,
    DocComment,
    Preprocessor,
    IncludePath,
    Macro,
    Operator,
    Count
};

// Line-carried state (fits in QTextBlock::userState together with brace depth).
enum State : int {
    Normal = 0,
    InBlockComment = 1,
    InDocComment = 2,
    InString = 3,       // string continued with backslash-newline
    InRawString = 4,    // R"delim( ... )delim"
    InPreprocessor = 5, // directive continued with backslash
};

struct Span
{
    int start;
    int length;
    Token token;
};

struct LineResult
{
    QVector<Span> spans;
    int endState = Normal;
    int braceDelta = 0;    // net { } on this line (outside strings/comments)
    int firstOpenBrace = -1;
};

// Tokenises one line. `rawDelimiter` carries the delimiter of an open raw string.
LineResult lexLine(QStringView line, int startState, QString *rawDelimiter = nullptr);

bool isKeyword(QStringView word);
bool isControlKeyword(QStringView word);
bool isKnownType(QStringView word);

// Word lists, used by code completion.
const QStringList &keywords();
const QStringList &standardIdentifiers();

} // namespace CppLexer
