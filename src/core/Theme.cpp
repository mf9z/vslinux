#include "Theme.h"

#include <QJsonDocument>
#include <QJsonObject>

QString ThemeColor::toString() const
{
    QString s = color.alpha() == 255 ? color.name(QColor::HexRgb).toUpper()
                                     : color.name(QColor::HexArgb).toUpper();
    if (bold)
        s += QStringLiteral(" bold");
    if (italic)
        s += QStringLiteral(" italic");
    return s;
}

ThemeColor ThemeColor::fromString(const QString &s)
{
    ThemeColor c;
    const auto parts = QStringView(s).split(u' ', Qt::SkipEmptyParts);
    for (QStringView p : parts) {
        if (p == u"bold")
            c.bold = true;
        else if (p == u"italic")
            c.italic = true;
        else
            c.color = QColor(p.toString());
    }
    return c;
}

bool Theme::loadFromJson(const QByteArray &json, QString *error)
{
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error)
            *error = pe.errorString();
        return false;
    }
    const QJsonObject o = doc.object();
    name = o.value(QStringLiteral("name")).toString();
    if (name.isEmpty()) {
        if (error)
            *error = QStringLiteral("Theme has no name");
        return false;
    }
    description = o.value(QStringLiteral("description")).toString();
    inherits = o.value(QStringLiteral("inherits")).toString();
    dark = o.value(QStringLiteral("type")).toString(QStringLiteral("dark")) != u"light";
    colors.clear();
    const QJsonObject c = o.value(QStringLiteral("colors")).toObject();
    colors.reserve(c.size());
    for (auto it = c.begin(); it != c.end(); ++it) {
        ThemeColor tc = ThemeColor::fromString(it.value().toString());
        if (tc.color.isValid())
            colors.insert(it.key(), tc);
    }
    return true;
}

QByteArray Theme::toJson() const
{
    QJsonObject o;
    o.insert(QStringLiteral("name"), name);
    o.insert(QStringLiteral("type"), dark ? QStringLiteral("dark") : QStringLiteral("light"));
    if (!description.isEmpty())
        o.insert(QStringLiteral("description"), description);
    if (!inherits.isEmpty())
        o.insert(QStringLiteral("inherits"), inherits);
    QJsonObject c;
    for (auto it = colors.cbegin(); it != colors.cend(); ++it)
        c.insert(it.key(), it.value().toString());
    o.insert(QStringLiteral("colors"), c);
    return QJsonDocument(o).toJson(QJsonDocument::Indented);
}

void Theme::resolveAgainst(const Theme &base)
{
    for (auto it = base.colors.cbegin(); it != base.colors.cend(); ++it) {
        if (!colors.contains(it.key()))
            colors.insert(it.key(), it.value());
    }
}

const QList<Theme::RoleInfo> &Theme::roles()
{
    static const QList<RoleInfo> r = {
        {"window", "Environment background", "Environment"},
        {"text", "Text", "Environment"},
        {"textDisabled", "Disabled text", "Environment"},
        {"accent", "Accent", "Environment"},
        {"link", "Hyperlink", "Environment"},
        {"icon", "Icon glyphs", "Environment"},
        {"border", "Borders", "Environment"},
        {"titleBar", "Title bar", "Title bar & menus"},
        {"titleBarText", "Title bar text", "Title bar & menus"},
        {"menuBar", "Menu bar", "Title bar & menus"},
        {"menuText", "Menu text", "Title bar & menus"},
        {"menuHover", "Menu hover", "Title bar & menus"},
        {"menuPopup", "Menu popup", "Title bar & menus"},
        {"menuPopupBorder", "Menu popup border", "Title bar & menus"},
        {"menuSeparator", "Menu separator", "Title bar & menus"},
        {"toolbar", "Toolbar", "Toolbars"},
        {"toolbarHover", "Toolbar button hover", "Toolbars"},
        {"toolbarPressed", "Toolbar button pressed", "Toolbars"},
        {"toolbarSeparator", "Toolbar separator", "Toolbars"},
        {"panel", "Tool window background", "Tool windows"},
        {"panelText", "Tool window text", "Tool windows"},
        {"panelHeader", "Tool window title", "Tool windows"},
        {"panelHeaderText", "Tool window title text", "Tool windows"},
        {"panelHeaderActive", "Active tool window accent", "Tool windows"},
        {"panelHeaderActiveText", "Active tool window title text", "Tool windows"},
        {"listHover", "List hover", "Tool windows"},
        {"listSelection", "List selection (inactive)", "Tool windows"},
        {"listSelectionActive", "List selection", "Tool windows"},
        {"listSelectionText", "List selection text", "Tool windows"},
        {"tabStrip", "Document well", "Document tabs"},
        {"tab", "Tab", "Document tabs"},
        {"tabText", "Tab text", "Document tabs"},
        {"tabHover", "Tab hover", "Document tabs"},
        {"tabActive", "Active tab", "Document tabs"},
        {"tabActiveText", "Active tab text", "Document tabs"},
        {"tabAccent", "Active tab accent", "Document tabs"},
        {"input", "Input background", "Controls"},
        {"inputText", "Input text", "Controls"},
        {"inputBorder", "Input border", "Controls"},
        {"inputFocusBorder", "Input focus border", "Controls"},
        {"button", "Button", "Controls"},
        {"buttonHover", "Button hover", "Controls"},
        {"buttonText", "Button text", "Controls"},
        {"buttonPrimary", "Primary button", "Controls"},
        {"buttonPrimaryText", "Primary button text", "Controls"},
        {"scrollTrack", "Scroll bar track", "Controls"},
        {"scrollThumb", "Scroll bar thumb", "Controls"},
        {"scrollThumbHover", "Scroll bar thumb hover", "Controls"},
        {"tooltip", "Tooltip", "Controls"},
        {"tooltipText", "Tooltip text", "Controls"},
        {"statusBar", "Status bar", "Status bar"},
        {"statusBarText", "Status bar text", "Status bar"},
        {"statusBarDebug", "Status bar (debugging)", "Status bar"},
        {"statusBarIdle", "Status bar (no solution)", "Status bar"},
        {"editor.background", "Background", "Editor"},
        {"editor.text", "Plain text", "Editor"},
        {"editor.gutter", "Line number margin", "Editor"},
        {"editor.indicatorMargin", "Indicator margin", "Editor"},
        {"editor.lineNumber", "Line numbers", "Editor"},
        {"editor.lineNumberActive", "Current line number", "Editor"},
        {"editor.currentLine", "Current line fill", "Editor"},
        {"editor.currentLineBorder", "Current line border", "Editor"},
        {"editor.selection", "Selection", "Editor"},
        {"editor.selectionInactive", "Inactive selection", "Editor"},
        {"editor.bracketMatch", "Brace matching", "Editor"},
        {"editor.findMatch", "Find match", "Editor"},
        {"editor.wordHighlight", "Highlighted references", "Editor"},
        {"editor.whitespace", "Visible whitespace", "Editor"},
        {"editor.indentGuide", "Indent guides", "Editor"},
        {"editor.foldMarker", "Outlining markers", "Editor"},
        {"editor.breakpoint", "Breakpoint glyph", "Editor"},
        {"editor.breakpointLine", "Breakpoint line", "Editor"},
        {"editor.debugLine", "Current statement", "Editor"},
        {"editor.errorSquiggle", "Error squiggle", "Editor"},
        {"editor.warningSquiggle", "Warning squiggle", "Editor"},
        {"editor.infoSquiggle", "Suggestion squiggle", "Editor"},
        {"editor.completion", "Completion list", "Editor"},
        {"editor.completionSelected", "Completion selection", "Editor"},
        {"syntax.plain", "Identifier", "Syntax"},
        {"syntax.keyword", "Keyword", "Syntax"},
        {"syntax.control", "Control keyword", "Syntax"},
        {"syntax.type", "Type / class", "Syntax"},
        {"syntax.namespace", "Namespace", "Syntax"},
        {"syntax.function", "Function", "Syntax"},
        {"syntax.string", "String", "Syntax"},
        {"syntax.char", "Character literal", "Syntax"},
        {"syntax.escape", "String escape", "Syntax"},
        {"syntax.number", "Number", "Syntax"},
        {"syntax.comment", "Comment", "Syntax"},
        {"syntax.docComment", "Doc comment", "Syntax"},
        {"syntax.preprocessor", "Preprocessor directive", "Syntax"},
        {"syntax.includePath", "Include path", "Syntax"},
        {"syntax.macro", "Macro", "Syntax"},
        {"syntax.operator", "Operator", "Syntax"},
    };
    return r;
}
