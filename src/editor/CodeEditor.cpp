#include "CodeEditor.h"
#include "Completer.h"
#include "CppHighlighter.h"

#include "core/IconProvider.h"
#include "core/Settings.h"
#include "core/ThemeManager.h"
#include "debug/BreakpointStore.h"

#include <QAbstractTextDocumentLayout>
#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QProcess>
#include <QRegularExpression>
#include <QScrollBar>
#include <QStandardPaths>
#include <QTextBlock>
#include <QToolTip>

// ------------------------------------------------------------------ margin

class EditorMargin : public QWidget
{
public:
    explicit EditorMargin(CodeEditor *e)
        : QWidget(e)
        , m_editor(e)
    {
        setMouseTracking(true);
        setCursor(Qt::ArrowCursor);
    }
    QSize sizeHint() const override { return {m_editor->marginWidth(), 0}; }

protected:
    void paintEvent(QPaintEvent *e) override { m_editor->paintMargin(e); }
    void mousePressEvent(QMouseEvent *e) override { m_editor->marginMousePress(e); }
    void mouseMoveEvent(QMouseEvent *e) override { m_editor->marginMouseMove(e); }
    void wheelEvent(QWheelEvent *e) override { QApplication::sendEvent(m_editor->viewport(), e); }

private:
    CodeEditor *m_editor;
};

namespace {

constexpr int kIndicatorWidth = 18;
constexpr int kChangeBarWidth = 5;
constexpr int kFoldWidth = 14;

bool isCodeSuffix(const QString &suffix)
{
    static const QStringList code = {QStringLiteral("c"), QStringLiteral("cc"), QStringLiteral("cpp"),
                                     QStringLiteral("cxx"), QStringLiteral("c++"), QStringLiteral("h"),
                                     QStringLiteral("hh"), QStringLiteral("hpp"), QStringLiteral("hxx"),
                                     QStringLiteral("inl"), QStringLiteral("ipp"), QStringLiteral("ino"),
                                     QStringLiteral("tpp"), QStringLiteral("cu"), QStringLiteral("glsl"),
                                     QStringLiteral("java"), QStringLiteral("cs")};
    return code.contains(suffix.toLower());
}

inline bool isIdent(QChar c) { return c.isLetterOrNumber() || c == u'_'; }

} // namespace

// ------------------------------------------------------------------ setup

CodeEditor::CodeEditor(QWidget *parent)
    : QPlainTextEdit(parent)
    , m_margin(new EditorMargin(this))
    , m_highlighter(new CppHighlighter(document()))
    , m_completer(new Completer(this))
{
    setObjectName(QStringLiteral("CodeEditor"));
    setFrameShape(QFrame::NoFrame);
    setLineWrapMode(QPlainTextEdit::NoWrap);
    setCenterOnScroll(false);
    setMouseTracking(true);
    document()->setDocumentMargin(2);

    connect(this, &QPlainTextEdit::blockCountChanged, this, &CodeEditor::updateMarginWidth);
    connect(this, &QPlainTextEdit::updateRequest, this, &CodeEditor::updateMarginArea);
    connect(this, &QPlainTextEdit::cursorPositionChanged, this, &CodeEditor::onCursorMoved);
    connect(document(), &QTextDocument::contentsChange, this, &CodeEditor::onContentsChange);
    connect(m_completer, &Completer::accepted, this, &CodeEditor::insertCompletion);

    m_wordTimer.setSingleShot(true);
    m_wordTimer.setInterval(250);
    connect(&m_wordTimer, &QTimer::timeout, this, &CodeEditor::updateWordHighlights);
    m_indexTimer.setSingleShot(true);
    m_indexTimer.setInterval(1500);
    connect(&m_indexTimer, &QTimer::timeout, this, [this] { m_completer->indexDocument(toPlainText()); });
    m_breakpointSyncTimer.setSingleShot(true);
    m_breakpointSyncTimer.setInterval(300);
    connect(&m_breakpointSyncTimer, &QTimer::timeout, this, &CodeEditor::syncBreakpointsFromBlocks);
    m_hoverTimer.setSingleShot(true);
    m_hoverTimer.setInterval(450);
    connect(&m_hoverTimer, &QTimer::timeout, this, [this] {
        const QString w = wordAt(m_hoverPos);
        if (!w.isEmpty())
            emit hoverEvaluate(w, viewport()->mapToGlobal(m_hoverPos));
    });

    connect(&BreakpointStore::instance(), &BreakpointStore::changed, this, [this](const QString &file) {
        if (!m_syncingBreakpoints && file == m_filePath)
            loadBreakpointsIntoBlocks();
    });
    connect(&BreakpointStore::instance(), &BreakpointStore::cleared, this, &CodeEditor::loadBreakpointsIntoBlocks);
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, &CodeEditor::applyTheme);
    connect(&Settings::instance(), &Settings::changed, this, [this](const QString &key) {
        if (key.startsWith(QLatin1String("editor/")))
            applySettings();
    });

    applySettings();
    applyTheme();
    updateMarginWidth();
}

CodeEditor::~CodeEditor() = default;

void CodeEditor::setFilePath(const QString &path)
{
    m_filePath = path;
    m_isCode = path.isEmpty() || isCodeSuffix(QFileInfo(path).suffix());
    m_highlighter->setEnabledHighlighting(m_isCode);
    loadBreakpointsIntoBlocks();
    m_indexTimer.start();
}

void CodeEditor::applySettings()
{
    QString family = Settings::str(QStringLiteral("editor/fontFamily"));
    if (family.isEmpty())
        family = Settings::defaultMonospaceFont();
    m_baseFontSize = qMax(6, Settings::integer(QStringLiteral("editor/fontSize")));
    QFont f(family);
    f.setStyleHint(QFont::Monospace);
    f.setFixedPitch(true);
    f.setPointSizeF(m_baseFontSize * m_zoomPercent / 100.0);
    setFont(f);

    m_tabSize = qBound(1, Settings::integer(QStringLiteral("editor/tabSize")), 16);
    m_insertSpaces = Settings::flag(QStringLiteral("editor/insertSpaces"));
    m_showLineNumbers = Settings::flag(QStringLiteral("editor/lineNumbers"));
    m_highlightCurrentLine = Settings::flag(QStringLiteral("editor/highlightCurrentLine"));
    m_autoBrace = Settings::flag(QStringLiteral("editor/autoBrace"));
    m_indentGuides = Settings::flag(QStringLiteral("editor/indentGuides"));
    m_folding = Settings::flag(QStringLiteral("editor/codeFolding"));
    m_highlightWord = Settings::flag(QStringLiteral("editor/highlightWord"));
    m_completion = Settings::flag(QStringLiteral("editor/completion"));
    setLineWrapMode(Settings::flag(QStringLiteral("editor/wordWrap")) ? QPlainTextEdit::WidgetWidth
                                                                     : QPlainTextEdit::NoWrap);
    QTextOption opt = document()->defaultTextOption();
    opt.setFlags(Settings::flag(QStringLiteral("editor/showWhitespace"))
                     ? (opt.flags() | QTextOption::ShowTabsAndSpaces)
                     : (opt.flags() & ~QTextOption::ShowTabsAndSpaces));
    document()->setDefaultTextOption(opt);

    const QFontMetricsF fm(f);
    setTabStopDistance(fm.horizontalAdvance(u' ') * m_tabSize);
    m_digitWidth = qCeil(fm.horizontalAdvance(u'9'));
    if (!m_folding)
        foldAll(false);
    updateMarginWidth();
    viewport()->update();
    m_margin->update();
}

void CodeEditor::applyTheme()
{
    const auto &tm = ThemeManager::instance();
    auto c = [&](const char *role) { return tm.color(QLatin1String(role)); };
    m_c.bg = c("editor.background");
    m_c.text = c("editor.text");
    m_c.gutter = c("editor.gutter");
    m_c.indicator = c("editor.indicatorMargin");
    m_c.lineNumber = c("editor.lineNumber");
    m_c.lineNumberActive = c("editor.lineNumberActive");
    m_c.currentLine = c("editor.currentLine");
    m_c.currentLineBorder = c("editor.currentLineBorder");
    m_c.selection = c("editor.selection");
    m_c.bracket = c("editor.bracketMatch");
    m_c.find = c("editor.findMatch");
    m_c.word = c("editor.wordHighlight");
    m_c.whitespace = c("editor.whitespace");
    m_c.indentGuide = c("editor.indentGuide");
    m_c.foldMarker = c("editor.foldMarker");
    m_c.breakpoint = c("editor.breakpoint");
    m_c.breakpointLine = c("editor.breakpointLine");
    m_c.debugLine = c("editor.debugLine");
    m_c.error = c("editor.errorSquiggle");
    m_c.warning = c("editor.warningSquiggle");
    m_c.info = c("editor.infoSquiggle");

    QPalette p = palette();
    p.setColor(QPalette::Base, m_c.bg);
    p.setColor(QPalette::Text, m_c.text);
    p.setColor(QPalette::Highlight, m_c.selection);
    p.setColor(QPalette::HighlightedText, QColor()); // keep syntax colours in selection
    p.setColor(QPalette::Inactive, QPalette::Highlight, tm.color(QStringLiteral("editor.selectionInactive")));
    setPalette(p);
    viewport()->setPalette(p);
    setStyleSheet(QStringLiteral("QPlainTextEdit#CodeEditor { background: %1; color: %2; border: none;"
                                 " selection-background-color: %3; }")
                      .arg(m_c.bg.name(), m_c.text.name(), m_c.selection.name()));
    rebuildExtraSelections();
    m_margin->update();
}

// ------------------------------------------------------------------ margin

int CodeEditor::marginWidth() const
{
    int w = kIndicatorWidth + kChangeBarWidth + 4;
    if (m_showLineNumbers)
        w += m_lineNumberWidth;
    if (m_folding && m_isCode)
        w += kFoldWidth;
    return w;
}

void CodeEditor::updateMarginWidth()
{
    const int digits = qMax(3, int(QString::number(qMax(1, blockCount())).size()));
    m_lineNumberWidth = m_digitWidth * digits + 10;
    setViewportMargins(marginWidth(), 0, 0, 0);
    const QRect cr = contentsRect();
    m_margin->setGeometry(QRect(cr.left(), cr.top(), marginWidth(), cr.height()));
}

void CodeEditor::updateMarginArea(const QRect &rect, int dy)
{
    if (dy)
        m_margin->scroll(0, dy);
    else
        m_margin->update(0, rect.y(), m_margin->width(), rect.height());
}

void CodeEditor::resizeEvent(QResizeEvent *e)
{
    QPlainTextEdit::resizeEvent(e);
    const QRect cr = contentsRect();
    m_margin->setGeometry(QRect(cr.left(), cr.top(), marginWidth(), cr.height()));
}

void CodeEditor::paintMargin(QPaintEvent *e)
{
    QPainter p(m_margin);
    p.fillRect(e->rect(), m_c.gutter);
    p.fillRect(QRect(0, e->rect().top(), kIndicatorWidth, e->rect().height()), m_c.indicator);

    const int lnLeft = kIndicatorWidth;
    const int changeLeft = lnLeft + (m_showLineNumbers ? m_lineNumberWidth : 0);
    const int foldLeft = changeLeft + kChangeBarWidth + 2;
    const int currentBlock = textCursor().blockNumber();

    QTextBlock block = firstVisibleBlock();
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    const int lineH = fontMetrics().height();
    QFont lnFont = font();
    p.setFont(lnFont);

    while (block.isValid() && top <= e->rect().bottom()) {
        const int height = qRound(blockBoundingRect(block).height());
        const int bottom = top + height;
        if (block.isVisible() && bottom >= e->rect().top()) {
            const int num = block.blockNumber();
            const BlockData *bd = CppHighlighter::data(block);

            if (m_showLineNumbers) {
                p.setPen(num == currentBlock ? m_c.lineNumberActive : m_c.lineNumber);
                p.drawText(QRect(lnLeft, top, m_lineNumberWidth - 6, lineH), Qt::AlignRight | Qt::AlignVCenter,
                           QString::number(num + 1));
            }
            // Indicator margin: breakpoint / bookmark / current statement.
            const int cy = top + lineH / 2;
            if (bd && bd->breakpoint) {
                p.setRenderHint(QPainter::Antialiasing);
                const bool enabled = BreakpointStore::instance().isEnabled(m_filePath, num + 1);
                const int r = qMin(lineH, kIndicatorWidth) / 2 - 2;
                if (enabled) {
                    p.setPen(Qt::NoPen);
                    p.setBrush(m_c.breakpoint);
                } else {
                    p.setPen(QPen(m_c.breakpoint, 1.5));
                    p.setBrush(Qt::NoBrush);
                }
                p.drawEllipse(QPoint(kIndicatorWidth / 2, cy), r, r);
                p.setRenderHint(QPainter::Antialiasing, false);
            }
            if (bd && bd->bookmark) {
                p.setPen(Qt::NoPen);
                p.setBrush(m_c.lineNumber);
                QPainterPath path;
                const int x = 4, w = 9, h = qMin(lineH - 2, 12), y = cy - h / 2;
                path.moveTo(x, y);
                path.lineTo(x + w, y);
                path.lineTo(x + w, y + h);
                path.lineTo(x + w / 2.0, y + h - 3);
                path.lineTo(x, y + h);
                path.closeSubpath();
                p.drawPath(path);
            }
            if (m_debugLine == num + 1) {
                p.setRenderHint(QPainter::Antialiasing);
                const int h = qMin(lineH - 2, 14);
                IconProvider::icon(QStringLiteral("debug-arrow")).paint(&p, QRect(2, cy - h / 2, h, h));
                p.setRenderHint(QPainter::Antialiasing, false);
            }
            // Change tracking bar (yellow = unsaved, green = saved).
            if (bd && bd->changeState) {
                p.fillRect(QRect(changeLeft + 1, top, kChangeBarWidth - 1, height),
                           bd->changeState == 1 ? QColor(0xEF, 0xD1, 0x29) : QColor(0x57, 0xA6, 0x4A));
            }
            // Outlining markers.
            if (m_folding && m_isCode && isFoldStart(block)) {
                const int s = 9;
                const QRect box(foldLeft + 1, cy - s / 2, s - 1, s - 1);
                p.setPen(m_c.foldMarker);
                p.setBrush(m_c.gutter);
                p.drawRect(box);
                p.drawLine(box.left() + 2, box.center().y(), box.right() - 2, box.center().y());
                if (bd && bd->folded)
                    p.drawLine(box.center().x(), box.top() + 2, box.center().x(), box.bottom() - 2);
            }
        }
        block = block.next();
        top = bottom;
    }
}

void CodeEditor::marginMousePress(QMouseEvent *e)
{
    const QTextCursor c = cursorForPosition(QPoint(0, int(e->position().y())));
    const QTextBlock block = c.block();
    if (!block.isValid())
        return;
    const int changeLeft = kIndicatorWidth + (m_showLineNumbers ? m_lineNumberWidth : 0);
    const int foldLeft = changeLeft + kChangeBarWidth + 2;
    const int x = int(e->position().x());
    if (e->button() == Qt::LeftButton && x < kIndicatorWidth) {
        QTextCursor tc(block);
        setTextCursor(tc);
        toggleBreakpointAtCursor();
        return;
    }
    if (e->button() == Qt::LeftButton && m_folding && m_isCode && x >= foldLeft && isFoldStart(block)) {
        const BlockData *bd = CppHighlighter::data(block);
        setFolded(block, !(bd && bd->folded));
        return;
    }
    if (e->button() == Qt::LeftButton && x >= kIndicatorWidth) {
        // Clicking line numbers selects the line, like VS.
        QTextCursor tc(block);
        tc.movePosition(QTextCursor::NextBlock, QTextCursor::KeepAnchor);
        if (tc.position() == block.position())
            tc.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
        setTextCursor(tc);
    }
}

void CodeEditor::marginMouseMove(QMouseEvent *e)
{
    if (e->buttons() & Qt::LeftButton && e->position().x() >= kIndicatorWidth) {
        QTextCursor tc = textCursor();
        const QTextCursor at = cursorForPosition(QPoint(0, int(e->position().y())));
        tc.setPosition(at.block().position(), QTextCursor::KeepAnchor);
        setTextCursor(tc);
    }
}

// ------------------------------------------------------------------ folding

bool CodeEditor::isFoldStart(const QTextBlock &b) const
{
    const BlockData *bd = CppHighlighter::data(b);
    if (!bd)
        return false;
    if (bd->braceDelta > 0)
        return true;
    if (bd->braceDelta == 0) {
        const QTextBlock next = b.next();
        if (next.isValid()) {
            const QString t = b.text().trimmed();
            const QString nt = next.text().trimmed();
            const BlockData *nd = CppHighlighter::data(next);
            return !t.isEmpty() && nt.startsWith(u'{') && nd && nd->braceDelta > 0 && !t.endsWith(u';')
                   && !t.startsWith(QLatin1String("//")) && !t.startsWith(u'#');
        }
    }
    // Multi-line /* */ comments fold too.
    return false;
}

QTextBlock CodeEditor::foldEnd(const QTextBlock &start) const
{
    const BlockData *bd = CppHighlighter::data(start);
    QTextBlock b = start;
    int depth = 0;
    if (bd && bd->braceDelta > 0) {
        depth = bd->braceDelta;
    } else {
        b = start.next(); // brace on the following line
        const BlockData *nd = CppHighlighter::data(b);
        depth = nd ? nd->braceDelta : 0;
    }
    b = b.next();
    while (b.isValid()) {
        if (const BlockData *d = CppHighlighter::data(b))
            depth += d->braceDelta;
        if (depth <= 0)
            return b;
        b = b.next();
    }
    return document()->lastBlock();
}

void CodeEditor::setFolded(const QTextBlock &start, bool fold)
{
    BlockData *bd = CppHighlighter::data(start);
    if (!bd)
        return;
    const QTextBlock end = foldEnd(start);
    if (end.blockNumber() <= start.blockNumber())
        return;
    bd->folded = fold;
    QTextBlock b = start.next();
    while (b.isValid() && b.blockNumber() <= end.blockNumber()) {
        if (fold) {
            b.setVisible(false);
        } else {
            b.setVisible(true);
            // Keep nested folded regions collapsed.
            BlockData *nd = CppHighlighter::data(b);
            if (nd && nd->folded && isFoldStart(b)) {
                const QTextBlock nestedEnd = foldEnd(b);
                b = nestedEnd.next();
                continue;
            }
        }
        b = b.next();
    }
    if (fold) {
        const int cb = textCursor().blockNumber();
        if (cb > start.blockNumber() && cb <= end.blockNumber()) {
            QTextCursor c(start);
            c.movePosition(QTextCursor::EndOfBlock);
            setTextCursor(c);
        }
    }
    document()->markContentsDirty(start.position(), end.position() + end.length() - start.position());
    // QPlainTextDocumentLayout needs a nudge to recompute heights.
    document()->documentLayout()->documentSizeChanged(document()->documentLayout()->documentSize());
    viewport()->update();
    m_margin->update();
}

void CodeEditor::toggleFoldAtCursor()
{
    QTextBlock b = textCursor().block();
    // Walk up to the nearest enclosing fold start.
    int depth = 0;
    while (b.isValid()) {
        const BlockData *bd = CppHighlighter::data(b);
        if (isFoldStart(b) && depth <= 0) {
            setFolded(b, !(bd && bd->folded));
            return;
        }
        if (bd)
            depth += bd->braceDelta < 0 ? 1 : (bd->braceDelta > 0 ? -1 : 0);
        b = b.previous();
    }
}

void CodeEditor::foldAll(bool fold)
{
    for (QTextBlock b = document()->firstBlock(); b.isValid(); b = b.next()) {
        if (!fold) {
            if (BlockData *bd = CppHighlighter::data(b))
                bd->folded = false;
            b.setVisible(true);
        }
    }
    if (fold) {
        // Collapse top-level regions only ("collapse to definitions").
        int depth = 0;
        for (QTextBlock b = document()->firstBlock(); b.isValid(); b = b.next()) {
            const BlockData *bd = CppHighlighter::data(b);
            if (depth == 0 && isFoldStart(b) && b.isVisible())
                setFolded(b, true);
            if (bd)
                depth = qMax(0, depth + bd->braceDelta);
        }
    } else {
        document()->markContentsDirty(0, document()->characterCount());
        document()->documentLayout()->documentSizeChanged(document()->documentLayout()->documentSize());
    }
    viewport()->update();
    m_margin->update();
}

// ------------------------------------------------------------------ painting

void CodeEditor::paintEvent(QPaintEvent *e)
{
    QPainter p(viewport());
    const QPointF offset = contentOffset();
    const QFontMetricsF fm(font());
    const qreal space = fm.horizontalAdvance(u' ');
    const qreal left = offset.x() + document()->documentMargin();

    // Current line border (VS draws an outline rather than a fill).
    if (m_highlightCurrentLine && !textCursor().hasSelection()) {
        const QTextBlock cb = textCursor().block();
        QRectF r = blockBoundingGeometry(cb).translated(offset);
        if (lineWrapMode() == NoWrap || cb.layout()->lineCount() <= 1) {
            r.setLeft(0);
            r.setWidth(viewport()->width());
        }
        if (m_c.currentLine != m_c.bg)
            p.fillRect(r, m_c.currentLine);
    }
    p.end();

    QPlainTextEdit::paintEvent(e);

    QPainter q(viewport());
    if (m_highlightCurrentLine && !textCursor().hasSelection()) {
        const QTextBlock cb = textCursor().block();
        QRectF r = blockBoundingGeometry(cb).translated(offset);
        r.setLeft(0);
        r.setWidth(viewport()->width() - 1);
        r.setHeight(r.height() - 1);
        q.setPen(QPen(m_c.currentLineBorder, 2));
        q.drawRect(r.adjusted(1, 1, 0, 0));
    }

    QTextBlock block = firstVisibleBlock();
    qreal top = blockBoundingGeometry(block).translated(offset).top();
    const qreal bottomLimit = e->rect().bottom();
    QPen guidePen(m_c.indentGuide, 1, Qt::DotLine);
    int lastIndentCols = 0;
    while (block.isValid() && top <= bottomLimit) {
        const qreal h = blockBoundingRect(block).height();
        if (block.isVisible()) {
            // Indent guides
            if (m_indentGuides && m_isCode) {
                const QString text = block.text();
                int cols = 0;
                bool blank = true;
                for (QChar c : text) {
                    if (c == u' ')
                        cols++;
                    else if (c == u'\t')
                        cols += m_tabSize - (cols % m_tabSize);
                    else {
                        blank = false;
                        break;
                    }
                }
                if (blank)
                    cols = lastIndentCols;
                else
                    lastIndentCols = cols;
                q.setPen(guidePen);
                // VS draws the structure guide at the indentation of the enclosing
                // scope, so the outermost guide sits at column 0.
                for (int col = 0; col < cols; col += m_tabSize) {
                    const qreal x = left + col * space + 0.5;
                    q.drawLine(QPointF(x, top), QPointF(x, top + h));
                }
            }
            // Folded adornment: "..." box after the line.
            const BlockData *bd = CppHighlighter::data(block);
            if (bd && bd->folded) {
                const QTextLayout *layout = block.layout();
                const QTextLine line = layout->lineAt(layout->lineCount() - 1);
                const qreal x = left + line.naturalTextWidth() + space;
                const QRectF box(x, top + 2, fm.horizontalAdvance(QStringLiteral("...")) + 6, fm.height() - 3);
                q.setPen(m_c.foldMarker);
                q.setBrush(Qt::NoBrush);
                q.drawRect(box);
                q.drawText(box, Qt::AlignCenter, QStringLiteral("..."));
            }
        }
        block = block.next();
        top += h;
    }
}

// ------------------------------------------------------------------ selections

void CodeEditor::rebuildExtraSelections()
{
    QList<QTextEdit::ExtraSelection> sels;
    // Breakpoint and current-statement lines (full width backgrounds).
    for (QTextBlock b = document()->firstBlock(); b.isValid(); b = b.next()) {
        const BlockData *bd = CppHighlighter::data(b);
        const bool isDebug = m_debugLine == b.blockNumber() + 1;
        if (!isDebug && !(bd && bd->breakpoint))
            continue;
        if (!isDebug && !BreakpointStore::instance().isEnabled(m_filePath, b.blockNumber() + 1))
            continue;
        QTextEdit::ExtraSelection s;
        s.cursor = QTextCursor(b);
        s.format.setBackground(isDebug ? m_c.debugLine : m_c.breakpointLine);
        s.format.setProperty(QTextFormat::FullWidthSelection, true);
        sels.append(s);
    }
    sels += m_wordSelections;
    sels += m_findSelections;
    sels += m_bracketSelections;

    for (const Diagnostic &d : std::as_const(m_diagnostics)) {
        if (d.line <= 0)
            continue;
        QTextBlock b = document()->findBlockByNumber(d.line - 1);
        if (!b.isValid())
            continue;
        const QString text = b.text();
        int start = qBound(0, d.column > 0 ? d.column - 1 : 0, int(text.size()));
        int end = start;
        if (d.column <= 0) {
            while (start < text.size() && text.at(start).isSpace())
                ++start;
            end = int(text.size());
        } else {
            while (end < text.size() && isIdent(text.at(end)))
                ++end;
            if (end == start)
                end = qMin(int(text.size()), start + 1);
        }
        if (end <= start) {
            // Diagnostic at end of line: underline the last character.
            start = qMax(0, int(text.size()) - 1);
            end = int(text.size());
        }
        QTextEdit::ExtraSelection s;
        s.cursor = QTextCursor(b);
        s.cursor.setPosition(b.position() + start);
        s.cursor.setPosition(b.position() + end, QTextCursor::KeepAnchor);
        s.format.setUnderlineStyle(QTextCharFormat::WaveUnderline);
        s.format.setUnderlineColor(d.severity == Diagnostic::Severity::Error     ? m_c.error
                                   : d.severity == Diagnostic::Severity::Warning ? m_c.warning
                                                                                 : m_c.info);
        sels.append(s);
    }
    setExtraSelections(sels);
}

void CodeEditor::setDiagnostics(const QVector<Diagnostic> &diags)
{
    if (diags == m_diagnostics)
        return;
    m_diagnostics = diags;
    rebuildExtraSelections();
}

void CodeEditor::setDebugLine(int line)
{
    if (m_debugLine == line)
        return;
    m_debugLine = line;
    if (line > 0) {
        QTextBlock b = document()->findBlockByNumber(line - 1);
        // Unfold if the statement is hidden.
        if (b.isValid() && !b.isVisible())
            foldAll(false);
        goToLine(line);
    }
    rebuildExtraSelections();
    m_margin->update();
}

void CodeEditor::setFindHighlights(const QString &text, QTextDocument::FindFlags flags, bool regex)
{
    m_findSelections.clear();
    if (!text.isEmpty()) {
        QTextCursor c(document());
        const QRegularExpression re(regex ? text : QRegularExpression::escape(text),
                                    flags & QTextDocument::FindCaseSensitively
                                        ? QRegularExpression::NoPatternOption
                                        : QRegularExpression::CaseInsensitiveOption);
        int guard = 0;
        while (guard++ < 5000) {
            c = regex || (flags & QTextDocument::FindWholeWords) == 0
                    ? document()->find(re, c, flags & ~QTextDocument::FindBackward)
                    : document()->find(text, c, flags & ~QTextDocument::FindBackward);
            if (c.isNull() || !c.hasSelection())
                break;
            QTextEdit::ExtraSelection s;
            s.cursor = c;
            s.format.setBackground(m_c.find);
            m_findSelections.append(s);
        }
    }
    rebuildExtraSelections();
}

void CodeEditor::updateWordHighlights()
{
    m_wordSelections.clear();
    if (m_highlightWord && m_isCode && !textCursor().hasSelection()) {
        const QString w = wordUnderCursor();
        if (w.size() >= 2 && !w.at(0).isDigit() && document()->characterCount() < 2'000'000) {
            QTextCursor c(document());
            int guard = 0;
            while (guard++ < 2000) {
                c = document()->find(w, c, QTextDocument::FindCaseSensitively | QTextDocument::FindWholeWords);
                if (c.isNull())
                    break;
                QTextEdit::ExtraSelection s;
                s.cursor = c;
                s.format.setBackground(m_c.word);
                m_wordSelections.append(s);
            }
            if (m_wordSelections.size() < 2)
                m_wordSelections.clear();
        }
    }
    rebuildExtraSelections();
}

void CodeEditor::updateBracketMatch()
{
    m_bracketSelections.clear();
    const QTextCursor cur = textCursor();
    const QString text = cur.block().text();
    const int col = cur.positionInBlock();
    static const QString open = QStringLiteral("([{"), close = QStringLiteral(")]}");
    int idx = -1;
    int pos = -1;
    if (col < text.size() && (open.contains(text.at(col)) || close.contains(text.at(col)))) {
        pos = cur.block().position() + col;
        idx = col;
    } else if (col > 0 && (open.contains(text.at(col - 1)) || close.contains(text.at(col - 1)))) {
        pos = cur.block().position() + col - 1;
        idx = col - 1;
    }
    if (idx >= 0) {
        const QChar ch = text.at(idx);
        const bool forward = open.contains(ch);
        const QChar match = forward ? close.at(open.indexOf(ch)) : open.at(close.indexOf(ch));
        int depth = 0;
        const QTextDocument *doc = document();
        const int n = doc->characterCount();
        int p = pos;
        int found = -1;
        int steps = 0;
        while (p >= 0 && p < n && steps++ < 200000) {
            const QChar c = doc->characterAt(p);
            if (c == ch)
                depth++;
            else if (c == match && --depth == 0) {
                found = p;
                break;
            }
            p += forward ? 1 : -1;
        }
        if (found >= 0) {
            for (int at : {pos, found}) {
                QTextEdit::ExtraSelection s;
                s.cursor = QTextCursor(document());
                s.cursor.setPosition(at);
                s.cursor.setPosition(at + 1, QTextCursor::KeepAnchor);
                s.format.setBackground(m_c.bracket);
                m_bracketSelections.append(s);
            }
        }
    }
}

void CodeEditor::onCursorMoved()
{
    const QTextCursor c = textCursor();
    const QString text = c.block().text();
    int col = 0;
    const int pib = c.positionInBlock();
    for (int i = 0; i < pib && i < text.size(); ++i)
        col += text.at(i) == u'\t' ? m_tabSize - (col % m_tabSize) : 1;
    emit cursorInfoChanged(c.blockNumber() + 1, col + 1, pib + 1);
    updateBracketMatch();
    rebuildExtraSelections();
    if (m_highlightWord)
        m_wordTimer.start();
    m_margin->update();
}

void CodeEditor::onContentsChange(int position, int removed, int added)
{
    Q_UNUSED(removed)
    // Change-tracking bars.
    QTextBlock b = document()->findBlock(position);
    const QTextBlock last = document()->findBlock(position + added);
    while (b.isValid()) {
        BlockData *bd = CppHighlighter::data(b);
        if (!bd) {
            bd = new BlockData;
            b.setUserData(bd);
        }
        if (document()->isModified() || bd->changeState)
            bd->changeState = 1;
        // Editing a folded header unfolds it.
        if (bd->folded) {
            bd->folded = false;
            for (QTextBlock h = b.next(); h.isValid() && !h.isVisible(); h = h.next())
                h.setVisible(true);
            document()->markContentsDirty(b.position(), document()->characterCount() - b.position() - 1);
        }
        if (b == last)
            break;
        b = b.next();
    }
    if (!m_filePath.isEmpty() && !BreakpointStore::instance().forFile(m_filePath).isEmpty())
        m_breakpointSyncTimer.start();
    m_indexTimer.start();
}

void CodeEditor::markSaved()
{
    for (QTextBlock b = document()->firstBlock(); b.isValid(); b = b.next())
        if (BlockData *bd = CppHighlighter::data(b); bd && bd->changeState == 1)
            bd->changeState = 2;
    m_margin->update();
}

// ------------------------------------------------------------------ breakpoints & bookmarks

void CodeEditor::loadBreakpointsIntoBlocks()
{
    QSet<int> lines;
    for (const Breakpoint &bp : BreakpointStore::instance().forFile(m_filePath))
        lines.insert(bp.line);
    for (QTextBlock b = document()->firstBlock(); b.isValid(); b = b.next()) {
        BlockData *bd = CppHighlighter::data(b);
        const bool want = lines.contains(b.blockNumber() + 1);
        if (!bd && !want)
            continue;
        if (!bd) {
            bd = new BlockData;
            b.setUserData(bd);
        }
        bd->breakpoint = want;
    }
    rebuildExtraSelections();
    m_margin->update();
}

void CodeEditor::syncBreakpointsFromBlocks()
{
    if (m_filePath.isEmpty())
        return;
    QVector<int> lines;
    for (QTextBlock b = document()->firstBlock(); b.isValid(); b = b.next())
        if (const BlockData *bd = CppHighlighter::data(b); bd && bd->breakpoint)
            lines.append(b.blockNumber() + 1);
    m_syncingBreakpoints = true;
    BreakpointStore::instance().replaceLines(m_filePath, lines);
    m_syncingBreakpoints = false;
    rebuildExtraSelections();
}

void CodeEditor::toggleBreakpointAtCursor()
{
    if (m_filePath.isEmpty())
        return;
    QTextBlock b = textCursor().block();
    BlockData *bd = CppHighlighter::data(b);
    if (!bd) {
        bd = new BlockData;
        b.setUserData(bd);
    }
    bd->breakpoint = !bd->breakpoint;
    m_syncingBreakpoints = true;
    if (bd->breakpoint)
        BreakpointStore::instance().add(m_filePath, b.blockNumber() + 1);
    else
        BreakpointStore::instance().remove(m_filePath, b.blockNumber() + 1);
    m_syncingBreakpoints = false;
    rebuildExtraSelections();
    m_margin->update();
}

void CodeEditor::toggleBookmarkAtCursor()
{
    QTextBlock b = textCursor().block();
    BlockData *bd = CppHighlighter::data(b);
    if (!bd) {
        bd = new BlockData;
        b.setUserData(bd);
    }
    bd->bookmark = !bd->bookmark;
    m_margin->update();
}

void CodeEditor::nextBookmark(bool backwards)
{
    const QTextBlock start = textCursor().block();
    QTextBlock b = backwards ? start.previous() : start.next();
    for (int pass = 0; pass < 2; ++pass) {
        while (b.isValid()) {
            if (const BlockData *bd = CppHighlighter::data(b); bd && bd->bookmark) {
                goToLine(b.blockNumber() + 1);
                return;
            }
            b = backwards ? b.previous() : b.next();
        }
        b = backwards ? document()->lastBlock() : document()->firstBlock(); // wrap around
    }
}

// ------------------------------------------------------------------ editing commands

QString CodeEditor::indentUnit() const
{
    return m_insertSpaces ? QString(m_tabSize, u' ') : QStringLiteral("\t");
}

QString CodeEditor::leadingWhitespace(const QString &s) const
{
    int i = 0;
    while (i < s.size() && (s.at(i) == u' ' || s.at(i) == u'\t'))
        ++i;
    return s.left(i);
}

void CodeEditor::goToLine(int line, int column)
{
    QTextBlock b = document()->findBlockByNumber(qMax(0, line - 1));
    if (!b.isValid())
        b = document()->lastBlock();
    if (!b.isVisible())
        foldAll(false);
    QTextCursor c(b);
    c.movePosition(QTextCursor::Right, QTextCursor::MoveAnchor, qBound(0, column - 1, b.length() - 1));
    setTextCursor(c);
    // Centre the line like VS does when navigating.
    const int visibleLines = viewport()->height() / qMax(1, fontMetrics().height());
    verticalScrollBar()->setValue(qMax(0, b.firstLineNumber() - visibleLines / 2));
    setFocus();
}

void CodeEditor::toggleComment(bool forceComment, bool forceUncomment)
{
    QTextCursor c = textCursor();
    QTextBlock first = document()->findBlock(c.selectionStart());
    QTextBlock last = document()->findBlock(c.selectionEnd());
    if (c.hasSelection() && c.selectionEnd() == last.position() && last != first)
        last = last.previous();
    // Decide direction and the column to insert "//" at.
    bool allCommented = true;
    int minIndent = INT_MAX;
    for (QTextBlock b = first; b.isValid(); b = b.next()) {
        const QString t = b.text();
        const QString trimmed = t.trimmed();
        if (!trimmed.isEmpty()) {
            minIndent = qMin(minIndent, int(leadingWhitespace(t).size()));
            if (!trimmed.startsWith(QLatin1String("//")))
                allCommented = false;
        }
        if (b == last)
            break;
    }
    if (minIndent == INT_MAX)
        minIndent = 0;
    const bool uncomment = forceUncomment || (!forceComment && allCommented);
    c.beginEditBlock();
    for (QTextBlock b = first; b.isValid(); b = b.next()) {
        const QString t = b.text();
        if (uncomment) {
            const int idx = int(t.indexOf(QLatin1String("//")));
            if (idx >= 0 && t.left(idx).trimmed().isEmpty()) {
                QTextCursor e(b);
                e.setPosition(b.position() + idx);
                const int len = (idx + 2 < t.size() && t.at(idx + 2) == u' ') ? 3 : 2;
                e.setPosition(b.position() + idx + len, QTextCursor::KeepAnchor);
                e.removeSelectedText();
            }
        } else if (!t.trimmed().isEmpty()) {
            QTextCursor e(b);
            e.setPosition(b.position() + minIndent);
            e.insertText(QStringLiteral("//"));
        }
        if (b == last)
            break;
    }
    c.endEditBlock();
}

void CodeEditor::duplicateLine()
{
    QTextCursor c = textCursor();
    c.beginEditBlock();
    if (c.hasSelection()) {
        QString sel = c.selectedText();
        const int end = c.selectionEnd();
        c.setPosition(end);
        c.insertText(sel.replace(QChar::ParagraphSeparator, u'\n'));
    } else {
        const QString line = c.block().text();
        c.movePosition(QTextCursor::EndOfBlock);
        c.insertText(u'\n' + line);
    }
    c.endEditBlock();
    setTextCursor(c);
}

void CodeEditor::deleteLine()
{
    QTextCursor c = textCursor();
    c.beginEditBlock();
    QTextBlock first = document()->findBlock(c.selectionStart());
    QTextBlock last = document()->findBlock(c.selectionEnd());
    c.setPosition(first.position());
    if (last.next().isValid())
        c.setPosition(last.next().position(), QTextCursor::KeepAnchor);
    else {
        c.setPosition(last.position() + last.length() - 1, QTextCursor::KeepAnchor);
        if (first.previous().isValid()) {
            c.setPosition(first.previous().position() + first.previous().length() - 1);
            c.setPosition(last.position() + last.length() - 1, QTextCursor::KeepAnchor);
        }
    }
    c.removeSelectedText();
    c.endEditBlock();
}

void CodeEditor::moveLines(int direction)
{
    QTextCursor c = textCursor();
    QTextBlock first = document()->findBlock(c.selectionStart());
    QTextBlock last = document()->findBlock(c.selectionEnd());
    if (c.hasSelection() && c.selectionEnd() == last.position() && last != first)
        last = last.previous();
    if ((direction < 0 && !first.previous().isValid()) || (direction > 0 && !last.next().isValid()))
        return;
    const int anchorOff = c.anchor() - first.position();
    const int posOff = c.position() - first.position();
    c.beginEditBlock();
    QTextCursor sel(document());
    sel.setPosition(first.position());
    sel.setPosition(last.position() + last.length() - 1, QTextCursor::KeepAnchor);
    const QString text = sel.selectedText();
    if (direction < 0) {
        const QTextBlock prev = first.previous();
        sel.setPosition(prev.position());
        sel.setPosition(last.position() + last.length() - 1, QTextCursor::KeepAnchor);
        const QString prevText = prev.text();
        sel.insertText(text + QChar::ParagraphSeparator + prevText);
        const int newStart = prev.position();
        c.setPosition(newStart + anchorOff);
        c.setPosition(newStart + posOff, QTextCursor::KeepAnchor);
    } else {
        const QTextBlock next = last.next();
        sel.setPosition(first.position());
        sel.setPosition(next.position() + next.length() - 1, QTextCursor::KeepAnchor);
        const QString nextText = next.text();
        const int start = first.position();
        sel.insertText(nextText + QChar::ParagraphSeparator + text);
        const int newStart = start + int(nextText.size()) + 1;
        c.setPosition(newStart + anchorOff);
        c.setPosition(newStart + posOff, QTextCursor::KeepAnchor);
    }
    c.endEditBlock();
    setTextCursor(c);
}

void CodeEditor::indentSelection(bool outdent)
{
    QTextCursor c = textCursor();
    QTextBlock first = document()->findBlock(c.selectionStart());
    QTextBlock last = document()->findBlock(c.selectionEnd());
    if (c.hasSelection() && c.selectionEnd() == last.position() && last != first)
        last = last.previous();
    c.beginEditBlock();
    for (QTextBlock b = first; b.isValid(); b = b.next()) {
        QTextCursor e(b);
        if (outdent) {
            const QString t = b.text();
            int remove = 0;
            if (!t.isEmpty() && t.at(0) == u'\t')
                remove = 1;
            else
                while (remove < m_tabSize && remove < t.size() && t.at(remove) == u' ')
                    ++remove;
            e.setPosition(b.position() + remove, QTextCursor::KeepAnchor);
            e.removeSelectedText();
        } else if (!b.text().isEmpty() || first == last) {
            e.insertText(indentUnit());
        }
        if (b == last)
            break;
    }
    c.endEditBlock();
}

void CodeEditor::formatDocument()
{
    const QString clangFormat = QStandardPaths::findExecutable(QStringLiteral("clang-format"));
    QString formatted;
    if (!clangFormat.isEmpty()) {
        QProcess p;
        QStringList args{QStringLiteral("--assume-filename=") + (m_filePath.isEmpty() ? QStringLiteral("a.cpp") : m_filePath)};
        if (QFileInfo(m_filePath).absoluteDir().exists())
            p.setWorkingDirectory(QFileInfo(m_filePath).absolutePath());
        // Without a .clang-format file, approximate the VS (Allman) style.
        args << QStringLiteral("--fallback-style={BasedOnStyle: Microsoft, IndentWidth: %1, UseTab: %2}")
                    .arg(m_tabSize).arg(m_insertSpaces ? QStringLiteral("Never") : QStringLiteral("Always"));
        p.start(clangFormat, args);
        p.write(toPlainText().toUtf8());
        p.closeWriteChannel();
        if (p.waitForFinished(5000) && p.exitCode() == 0)
            formatted = QString::fromUtf8(p.readAllStandardOutput());
    }
    if (formatted.isEmpty()) {
        // Built-in re-indenter driven by the lexer's brace depth.
        QStringList out;
        int depth = 0;
        int state = CppLexer::Normal;
        QString raw;
        for (QTextBlock b = document()->firstBlock(); b.isValid(); b = b.next()) {
            const QString t = b.text();
            const QString trimmed = t.trimmed();
            const auto res = CppLexer::lexLine(t, state, &raw);
            const bool keepAsIs = state != CppLexer::Normal || trimmed.startsWith(u'#');
            int lineDepth = depth;
            if (trimmed.startsWith(u'}'))
                lineDepth = qMax(0, depth - 1);
            const bool label = trimmed.startsWith(QLatin1String("case ")) || trimmed.startsWith(QLatin1String("default:"))
                               || trimmed == u"public:" || trimmed == u"private:" || trimmed == u"protected:";
            if (label)
                lineDepth = qMax(0, lineDepth - 1);
            QString indent;
            for (int i = 0; i < lineDepth; ++i)
                indent += indentUnit();
            out << (keepAsIs || trimmed.isEmpty() ? (trimmed.isEmpty() ? QString() : t) : indent + trimmed);
            depth = qMax(0, depth + res.braceDelta);
            state = res.endState;
        }
        formatted = out.join(u'\n');
    }
    if (formatted == toPlainText())
        return;
    const int line = textCursor().blockNumber();
    const int scroll = verticalScrollBar()->value();
    QTextCursor c(document());
    c.beginEditBlock();
    c.select(QTextCursor::Document);
    c.insertText(formatted);
    c.endEditBlock();
    QTextCursor back(document()->findBlockByNumber(qMin(line, blockCount() - 1)));
    setTextCursor(back);
    verticalScrollBar()->setValue(scroll);
}

void CodeEditor::zoomBy(int steps)
{
    static const int levels[] = {20, 50, 70, 80, 90, 100, 110, 125, 150, 175, 200, 250, 300, 400};
    int idx = 5;
    for (int i = 0; i < int(std::size(levels)); ++i)
        if (levels[i] <= m_zoomPercent)
            idx = i;
    idx = qBound(0, idx + steps, int(std::size(levels)) - 1);
    setZoomPercent(levels[idx]);
}

void CodeEditor::setZoomPercent(int percent)
{
    percent = qBound(20, percent, 400);
    if (percent == m_zoomPercent)
        return;
    m_zoomPercent = percent;
    applySettings();
    emit zoomChanged(percent);
}

QString CodeEditor::wordUnderCursor() const
{
    const QTextCursor c = textCursor();
    const QString t = c.block().text();
    int s = c.positionInBlock(), e = s;
    while (s > 0 && isIdent(t.at(s - 1)))
        --s;
    while (e < t.size() && isIdent(t.at(e)))
        ++e;
    return t.mid(s, e - s);
}

QString CodeEditor::wordAt(const QPoint &pos) const
{
    const QTextCursor c = cursorForPosition(pos);
    const QString t = c.block().text();
    int s = c.positionInBlock(), e = s;
    if (s >= t.size() || !isIdent(t.at(s)))
        return {};
    // Include member access chains like a.b->c for debugger hovers.
    while (s > 0 && (isIdent(t.at(s - 1)) || t.at(s - 1) == u'.'
                     || (t.at(s - 1) == u'>' && s > 1 && t.at(s - 2) == u'-')))
        s -= (t.at(s - 1) == u'>') ? 2 : 1;
    while (e < t.size() && isIdent(t.at(e)))
        ++e;
    return t.mid(s, e - s);
}

// ------------------------------------------------------------------ completion

void CodeEditor::triggerCompletion()
{
    const QString prefix = wordUnderCursor();
    QTextCursor c = textCursor();
    c.movePosition(QTextCursor::Left, QTextCursor::MoveAnchor, 0);
    m_completer->indexDocument(toPlainText());
    m_completer->showFor(prefix, cursorRect(), true);
}

void CodeEditor::insertCompletion(const QString &word, const QString &prefix)
{
    QTextCursor c = textCursor();
    c.movePosition(QTextCursor::Left, QTextCursor::KeepAnchor, int(prefix.size()));
    c.insertText(word);
    setTextCursor(c);
}

// ------------------------------------------------------------------ input

bool CodeEditor::handleAutoPairs(QKeyEvent *e)
{
    if (!m_autoBrace || !m_isCode)
        return false;
    const QString t = e->text();
    if (t.size() != 1)
        return false;
    const QChar ch = t.at(0);
    QTextCursor c = textCursor();
    const QString line = c.block().text();
    const int col = c.positionInBlock();
    const QChar next = col < line.size() ? line.at(col) : QChar();

    static const QString closers = QStringLiteral(")]}\"'");
    if (closers.contains(ch) && next == ch && !c.hasSelection()) {
        c.movePosition(QTextCursor::Right);
        setTextCursor(c);
        return true;
    }
    QChar closer;
    switch (ch.unicode()) {
    case '(': closer = u')'; break;
    case '[': closer = u']'; break;
    case '{': closer = u'}'; break;
    case '"':
    case '\'': {
        // Do not pair inside identifiers (it's, x').
        const QChar prev = col > 0 ? line.at(col - 1) : QChar();
        if (isIdent(prev) || prev == u'\\')
            return false;
        closer = ch;
        break;
    }
    default:
        return false;
    }
    if (!next.isNull() && !next.isSpace() && !QStringLiteral(")]};,").contains(next))
        return false;
    c.beginEditBlock();
    if (c.hasSelection()) {
        const QString sel = c.selectedText();
        c.insertText(QString(ch) + sel + closer);
    } else {
        c.insertText(QString(ch) + closer);
        c.movePosition(QTextCursor::Left);
    }
    c.endEditBlock();
    setTextCursor(c);
    return true;
}

void CodeEditor::handleReturn(bool shift)
{
    Q_UNUSED(shift)
    QTextCursor c = textCursor();
    const QString line = c.block().text();
    const int col = c.positionInBlock();
    const QString before = line.left(col);
    const QString after = line.mid(col);
    QString indent = leadingWhitespace(line);
    if (indent.size() > before.size())
        indent = before;
    const QString trimmedBefore = before.trimmed();
    c.beginEditBlock();
    if (m_isCode && trimmedBefore.endsWith(u'{')) {
        if (after.trimmed().startsWith(u'}')) {
            c.insertText(u'\n' + indent + indentUnit());
            const int pos = c.position();
            c.insertText(u'\n' + indent);
            c.setPosition(pos);
        } else {
            c.insertText(u'\n' + indent + indentUnit());
        }
    } else if (m_isCode && (trimmedBefore.endsWith(u':') && (trimmedBefore.startsWith(QLatin1String("case "))
                                                              || trimmedBefore == u"default:"
                                                              || trimmedBefore.endsWith(QLatin1String("public:"))
                                                              || trimmedBefore.endsWith(QLatin1String("private:"))
                                                              || trimmedBefore.endsWith(QLatin1String("protected:"))))) {
        c.insertText(u'\n' + indent + indentUnit());
    } else {
        c.insertText(u'\n' + indent);
    }
    c.endEditBlock();
    setTextCursor(c);
    ensureCursorVisible();
}

void CodeEditor::keyPressEvent(QKeyEvent *e)
{
    if (m_completer->handleKey(e))
        return;
    const auto mods = e->modifiers();
    const bool ctrl = mods & Qt::ControlModifier;
    const bool shift = mods & Qt::ShiftModifier;
    const bool alt = mods & Qt::AltModifier;

    if (ctrl && e->key() == Qt::Key_Space) {
        triggerCompletion();
        return;
    }
    if (alt && (e->key() == Qt::Key_Up || e->key() == Qt::Key_Down)) {
        moveLines(e->key() == Qt::Key_Up ? -1 : 1);
        return;
    }
    switch (e->key()) {
    case Qt::Key_Insert:
        if (!mods) {
            setOverwriteMode(!overwriteMode());
            emit overwriteChanged(overwriteMode());
            return;
        }
        break;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        if (ctrl) {
            // Ctrl+Enter: open line above; Ctrl+Shift+Enter: below.
            QTextCursor c = textCursor();
            const QString indent = leadingWhitespace(c.block().text());
            c.beginEditBlock();
            if (shift) {
                c.movePosition(QTextCursor::EndOfBlock);
                c.insertText(u'\n' + indent);
            } else {
                c.movePosition(QTextCursor::StartOfBlock);
                c.insertText(indent + u'\n');
                c.movePosition(QTextCursor::PreviousBlock);
                c.movePosition(QTextCursor::EndOfBlock);
            }
            c.endEditBlock();
            setTextCursor(c);
            return;
        }
        handleReturn(shift);
        return;
    case Qt::Key_Tab:
        if (!ctrl) {
            QTextCursor c = textCursor();
            if (c.hasSelection() && document()->findBlock(c.selectionStart()) != document()->findBlock(c.selectionEnd())) {
                indentSelection(false);
            } else if (m_insertSpaces) {
                int col = 0;
                const QString t = c.block().text();
                for (int i = 0; i < c.positionInBlock(); ++i)
                    col += t.at(i) == u'\t' ? m_tabSize - col % m_tabSize : 1;
                c.insertText(QString(m_tabSize - col % m_tabSize, u' '));
            } else {
                c.insertText(QStringLiteral("\t"));
            }
            return;
        }
        break;
    case Qt::Key_Backtab:
        indentSelection(true);
        return;
    case Qt::Key_Home:
        if (!ctrl) {
            QTextCursor c = textCursor();
            const int ws = int(leadingWhitespace(c.block().text()).size());
            const int target = c.positionInBlock() == ws ? 0 : ws;
            c.setPosition(c.block().position() + target, shift ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor);
            setTextCursor(c);
            return;
        }
        break;
    case Qt::Key_Backspace:
        if (!mods && !textCursor().hasSelection()) {
            QTextCursor c = textCursor();
            const QString t = c.block().text();
            const int col = c.positionInBlock();
            // Delete an empty auto-inserted pair.
            if (m_autoBrace && col > 0 && col < t.size()) {
                const QString pair = t.mid(col - 1, 2);
                if (pair == u"()" || pair == u"[]" || pair == u"{}" || pair == u"\"\"" || pair == u"''") {
                    c.movePosition(QTextCursor::Left);
                    c.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor, 2);
                    c.removeSelectedText();
                    return;
                }
            }
            // Smart backspace in leading spaces: back to the previous tab stop.
            if (m_insertSpaces && col > 0 && t.left(col).trimmed().isEmpty() && !t.left(col).contains(u'\t')) {
                const int remove = ((col - 1) % m_tabSize) + 1;
                c.movePosition(QTextCursor::Left, QTextCursor::KeepAnchor, remove);
                c.removeSelectedText();
                return;
            }
        }
        break;
    case Qt::Key_BraceRight:
        if (m_isCode) {
            QTextCursor c = textCursor();
            const QString t = c.block().text();
            const QString before = t.left(c.positionInBlock());
            if (!before.isEmpty() && before.trimmed().isEmpty() && !(c.positionInBlock() < t.size() && t.at(c.positionInBlock()) == u'}')) {
                c.beginEditBlock();
                c.movePosition(QTextCursor::StartOfBlock);
                c.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor, int(before.size()));
                QString ws = before;
                if (ws.endsWith(u'\t'))
                    ws.chop(1);
                else
                    ws.chop(qMin(int(ws.size()), m_tabSize));
                c.insertText(ws + u'}');
                c.endEditBlock();
                setTextCursor(c);
                return;
            }
        }
        break;
    default:
        break;
    }

    if (!ctrl && handleAutoPairs(e))
        return;

    QPlainTextEdit::keyPressEvent(e);

    // Completion trigger: identifier typing.
    if (m_completion && m_isCode && !ctrl && !alt) {
        const QString t = e->text();
        if (t.size() == 1 && isIdent(t.at(0))) {
            const QString prefix = wordUnderCursor();
            if (prefix.size() >= 2 && !prefix.at(0).isDigit())
                m_completer->showFor(prefix, cursorRect(), false);
            else
                m_completer->hide();
        } else if (!t.isEmpty() || e->key() == Qt::Key_Left || e->key() == Qt::Key_Right) {
            m_completer->hide();
        } else if (e->key() == Qt::Key_Backspace && m_completer->isVisible()) {
            const QString prefix = wordUnderCursor();
            if (prefix.size() >= 1)
                m_completer->showFor(prefix, cursorRect(), false);
            else
                m_completer->hide();
        }
    }
}

void CodeEditor::wheelEvent(QWheelEvent *e)
{
    if (e->modifiers() & Qt::ControlModifier) {
        const int d = e->angleDelta().y();
        if (d)
            zoomBy(d > 0 ? 1 : -1);
        e->accept();
        return;
    }
    m_completer->hide();
    QPlainTextEdit::wheelEvent(e);
}

void CodeEditor::focusOutEvent(QFocusEvent *e)
{
    m_completer->hide();
    QPlainTextEdit::focusOutEvent(e);
}

void CodeEditor::mouseMoveEvent(QMouseEvent *e)
{
    m_hoverPos = e->position().toPoint();
    if (!(e->buttons() & Qt::LeftButton))
        m_hoverTimer.start();
    QPlainTextEdit::mouseMoveEvent(e);
}

bool CodeEditor::event(QEvent *e)
{
    if (e->type() == QEvent::ToolTip) {
        auto *he = static_cast<QHelpEvent *>(e);
        const QPoint vp = viewport()->mapFrom(this, he->pos());
        const QTextCursor c = cursorForPosition(vp);
        const int line = c.blockNumber() + 1;
        const int col = c.positionInBlock() + 1;
        QStringList msgs;
        for (const Diagnostic &d : std::as_const(m_diagnostics)) {
            if (d.line != line)
                continue;
            const int start = qMax(1, d.column);
            if (d.column <= 0 || (col >= start - 1 && col <= start + 40))
                msgs << (d.code.isEmpty() || d.code == u"GCC" ? d.message : d.code + QStringLiteral(": ") + d.message);
        }
        if (!msgs.isEmpty()) {
            QToolTip::showText(he->globalPos(), msgs.join(u'\n'), this);
            return true;
        }
        QToolTip::hideText();
        e->ignore();
        return true;
    }
    return QPlainTextEdit::event(e);
}

void CodeEditor::contextMenuEvent(QContextMenuEvent *e)
{
    // Move the caret to the click position first, like VS.
    if (!textCursor().hasSelection())
        setTextCursor(cursorForPosition(e->pos()));
    QMenu *menu = new QMenu(this);
    emit contextMenuAboutToShow(menu);
    if (menu->isEmpty()) {
        delete menu;
        menu = createStandardContextMenu();
    }
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->popup(e->globalPos());
}
