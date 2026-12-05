#pragma once

#include "CppLexer.h"

#include <QSyntaxHighlighter>
#include <QTextBlockUserData>
#include <array>

// Per-line data kept alongside the text: folding info from the lexer plus
// gutter markers that must move with the line when text is edited.
class BlockData : public QTextBlockUserData
{
public:
    int braceDelta = 0;
    int firstOpenBrace = -1;
    QString rawDelimiter;
    bool breakpoint = false;
    bool bookmark = false;
    bool folded = false;
    quint8 changeState = 0; // 0 untouched, 1 edited (unsaved), 2 edited and saved
};

class CppHighlighter : public QSyntaxHighlighter
{
    Q_OBJECT
public:
    explicit CppHighlighter(QTextDocument *doc);

    void setEnabledHighlighting(bool on); // plain text files get folding data only
    void reloadFormats();

    static BlockData *data(const QTextBlock &block);

protected:
    void highlightBlock(const QString &text) override;

private:
    std::array<QTextCharFormat, size_t(CppLexer::Token::Count)> m_formats;
    bool m_enabled = true;
};
