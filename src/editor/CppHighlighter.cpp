#include "CppHighlighter.h"

#include "core/ThemeManager.h"

using CppLexer::Token;

CppHighlighter::CppHighlighter(QTextDocument *doc)
    : QSyntaxHighlighter(doc)
{
    reloadFormats();
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, [this] {
        reloadFormats();
        rehighlight();
    });
}

void CppHighlighter::setEnabledHighlighting(bool on)
{
    if (m_enabled == on)
        return;
    m_enabled = on;
    rehighlight();
}

BlockData *CppHighlighter::data(const QTextBlock &block)
{
    return static_cast<BlockData *>(block.userData());
}

void CppHighlighter::reloadFormats()
{
    const Theme &t = ThemeManager::instance().current();
    auto fmt = [&](Token tok, const char *role) {
        const ThemeColor c = t.entry(QLatin1String(role));
        QTextCharFormat f;
        if (c.color.isValid())
            f.setForeground(c.color);
        if (c.bold)
            f.setFontWeight(QFont::Bold);
        if (c.italic)
            f.setFontItalic(true);
        m_formats[size_t(tok)] = f;
    };
    fmt(Token::Plain, "syntax.plain");
    fmt(Token::Keyword, "syntax.keyword");
    fmt(Token::Control, "syntax.control");
    fmt(Token::Type, "syntax.type");
    fmt(Token::Namespace, "syntax.namespace");
    fmt(Token::Function, "syntax.function");
    fmt(Token::String, "syntax.string");
    fmt(Token::Char, "syntax.char");
    fmt(Token::Escape, "syntax.escape");
    fmt(Token::Number, "syntax.number");
    fmt(Token::Comment, "syntax.comment");
    fmt(Token::DocComment, "syntax.docComment");
    fmt(Token::Preprocessor, "syntax.preprocessor");
    fmt(Token::IncludePath, "syntax.includePath");
    fmt(Token::Macro, "syntax.macro");
    fmt(Token::Operator, "syntax.operator");
}

void CppHighlighter::highlightBlock(const QString &text)
{
    BlockData *bd = data(currentBlock());
    if (!bd) {
        bd = new BlockData;
        setCurrentBlockUserData(bd);
    }
    int prevState = previousBlockState();
    if (prevState < 0)
        prevState = CppLexer::Normal;

    QString rawDelim;
    if (prevState == CppLexer::InRawString) {
        if (BlockData *prev = data(currentBlock().previous()))
            rawDelim = prev->rawDelimiter;
    }

    const CppLexer::LineResult res = CppLexer::lexLine(text, m_enabled ? prevState : CppLexer::Normal, &rawDelim);
    bd->braceDelta = res.braceDelta;
    bd->firstOpenBrace = res.firstOpenBrace;
    bd->rawDelimiter = res.endState == CppLexer::InRawString ? rawDelim : QString();

    if (!m_enabled) {
        setCurrentBlockState(CppLexer::Normal);
        return;
    }
    for (const CppLexer::Span &sp : res.spans) {
        if (sp.token == Token::Plain)
            continue; // the editor's default text colour already applies
        setFormat(sp.start, sp.length, m_formats[size_t(sp.token)]);
    }
    setCurrentBlockState(res.endState);
}
