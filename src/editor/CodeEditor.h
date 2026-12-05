#pragma once

#include "build/Diagnostic.h"

#include <QPlainTextEdit>
#include <QTimer>
#include <QVector>

class CppHighlighter;
class Completer;
class EditorMargin;

class CodeEditor : public QPlainTextEdit
{
    Q_OBJECT
public:
    explicit CodeEditor(QWidget *parent = nullptr);
    ~CodeEditor() override;

    void setFilePath(const QString &path);
    QString filePath() const { return m_filePath; }
    bool isCodeFile() const { return m_isCode; }

    // Diagnostics / debugging decorations
    void setDiagnostics(const QVector<Diagnostic> &diags);
    const QVector<Diagnostic> &diagnostics() const { return m_diagnostics; }
    void setDebugLine(int line); // 1-based, 0 clears
    int debugLine() const { return m_debugLine; }
    void setFindHighlights(const QString &text, QTextDocument::FindFlags flags, bool regex);

    // Navigation & editing commands (wired to menu actions)
    void goToLine(int line, int column = 1);
    void toggleComment(bool forceComment, bool forceUncomment);
    void duplicateLine();
    void deleteLine();
    void moveLines(int direction);
    void indentSelection(bool outdent);
    void formatDocument();
    void toggleBreakpointAtCursor();
    void toggleBookmarkAtCursor();
    void nextBookmark(bool backwards);
    void toggleFoldAtCursor();
    void foldAll(bool fold);
    void zoomBy(int steps);
    void setZoomPercent(int percent);
    int zoomPercent() const { return m_zoomPercent; }
    void triggerCompletion();
    void markSaved(); // turns yellow change bars green
    QString wordUnderCursor() const;
    QString wordAt(const QPoint &viewportPos) const;
    int currentLine() const { return textCursor().blockNumber() + 1; }

    void applySettings();

    // margin painting / mouse (called by EditorMargin)
    int marginWidth() const;
    void paintMargin(QPaintEvent *e);
    void marginMousePress(QMouseEvent *e);
    void marginMouseMove(QMouseEvent *e);

signals:
    void cursorInfoChanged(int line, int column, int character);
    void zoomChanged(int percent);
    void overwriteChanged(bool overwrite);
    void hoverEvaluate(const QString &expression, const QPoint &globalPos);
    void runToCursorRequested(int line);
    void contextMenuAboutToShow(QMenu *menu);

protected:
    void keyPressEvent(QKeyEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    void paintEvent(QPaintEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
    bool event(QEvent *e) override;
    void contextMenuEvent(QContextMenuEvent *e) override;
    void focusOutEvent(QFocusEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;

private:
    void updateMarginWidth();
    void updateMarginArea(const QRect &rect, int dy);
    void onCursorMoved();
    void onContentsChange(int position, int removed, int added);
    void rebuildExtraSelections();
    void updateWordHighlights();
    void updateBracketMatch();
    void syncBreakpointsFromBlocks();
    void loadBreakpointsIntoBlocks();
    void applyTheme();
    bool handleAutoPairs(QKeyEvent *e);
    void handleReturn(bool shift);
    void insertCompletion(const QString &word, const QString &prefix);
    QString indentUnit() const;
    QString leadingWhitespace(const QString &s) const;
    QTextBlock foldEnd(const QTextBlock &start) const;
    bool isFoldStart(const QTextBlock &b) const;
    void setFolded(const QTextBlock &start, bool fold);

    friend class EditorMargin;
    EditorMargin *m_margin;
    CppHighlighter *m_highlighter;
    Completer *m_completer;
    QString m_filePath;
    bool m_isCode = true;
    QVector<Diagnostic> m_diagnostics;
    int m_debugLine = 0;

    QList<QTextEdit::ExtraSelection> m_findSelections;
    QList<QTextEdit::ExtraSelection> m_wordSelections;
    QList<QTextEdit::ExtraSelection> m_bracketSelections;
    QTimer m_wordTimer;
    QTimer m_indexTimer;
    QTimer m_breakpointSyncTimer;
    QTimer m_hoverTimer;
    QPoint m_hoverPos;

    int m_zoomPercent = 100;
    int m_baseFontSize = 10;
    bool m_showLineNumbers = true;
    bool m_highlightCurrentLine = true;
    bool m_autoBrace = true;
    bool m_indentGuides = true;
    bool m_folding = true;
    bool m_highlightWord = true;
    bool m_completion = true;
    int m_tabSize = 4;
    bool m_insertSpaces = true;
    bool m_syncingBreakpoints = false;

    // cached geometry / colours for the margin
    int m_digitWidth = 8;
    int m_lineNumberWidth = 30;
    struct Colors
    {
        QColor bg, text, gutter, indicator, lineNumber, lineNumberActive, currentLineBorder, currentLine,
            selection, bracket, find, word, whitespace, indentGuide, foldMarker, breakpoint, breakpointLine,
            debugLine, error, warning, info;
    } m_c;
};
