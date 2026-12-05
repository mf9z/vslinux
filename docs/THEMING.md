# Theming

Visual Studio Linux's whole UI is driven by a single colour **theme**: the window chrome,
tool windows, dialogs, the editor and the syntax highlighting. Five themes are
built in (Dark, Light, Blue, Midnight Purple, High Contrast), and you can create
your own in the theme editor or by hand.

![Theme editor](images/themes.png)

## The theme editor

**Tools > Themes...** (or **Tools > Options > Environment > Themes**):

- The list on the left shows every theme. Built-in themes are marked and are
  read-only; editing one offers to duplicate it first.
- **New / Rename / Delete / Import / Export** are on the toolbar above the list.
- The role tree shows every colour, grouped like Visual Studio's *Fonts and
  Colors* page. Double-click a colour (or press Enter) to pick a new one. Syntax
  roles also have **Bold** and **Italic**.
- **Use Default** resets a role to the value it inherits.
- The preview at the top shows a miniature IDE with the theme applied. Turn on
  **Preview changes in the whole IDE** to watch the real window change as you edit.
- **OK / Apply** saves the theme to your themes folder. **Cancel** reverts.

## Theme files

Themes are JSON files. Built-ins are compiled into the binary (see
`resources/themes/`). User themes live in:

```
~/.local/share/VisualStudioLinux/VisualStudioLinux/themes/*.json
```

A theme can **inherit** from another theme and override only what it changes:

```json
{
  "name": "Solar Night",
  "type": "dark",
  "inherits": "Dark",
  "description": "Dark with warm accents.",
  "colors": {
    "accent": "#E8A33D",
    "statusBar": "#B5651D",
    "tabAccent": "#E8A33D",
    "syntax.keyword": "#E8A33D bold",
    "syntax.comment": "#7A8B6F italic"
  }
}
```

| Key | Meaning |
|---|---|
| `name` | Display name; must be unique. User themes can't shadow a built-in name. |
| `type` | `dark` or `light`. Picks the base Qt palette and the icon set. |
| `inherits` | Optional parent theme. Any role not listed is taken from it, recursively. |
| `description` | Optional, shown in the theme list tooltip. |
| `colors` | Map of role → value. A value is `#RRGGBB` or `#AARRGGBB`, optionally followed by `bold` and/or `italic`. |

A theme without `inherits` must define every role (`tst_theme` checks this for
the built-ins).

## How it works

`ThemeManager` resolves the inheritance chain once, builds a `QPalette`, and
expands a QSS template, replacing each `@role@` placeholder with the
colour and each `@icon:name@` with a recoloured SVG. Icons are drawn in
`#424242` and recoloured to the theme's `icon` role on load, with a cache. The
editor reads `editor.*` and `syntax.*` roles directly. Switching themes emits
`themeChanged()`, so the whole IDE restyles in place without a restart.

## Role reference


### Environment

| Role | Shown as |
|---|---|
| `window` | Environment background |
| `text` | Text |
| `textDisabled` | Disabled text |
| `accent` | Accent |
| `link` | Hyperlink |
| `icon` | Icon glyphs |
| `border` | Borders |

### Title bar & menus

| Role | Shown as |
|---|---|
| `titleBar` | Title bar |
| `titleBarText` | Title bar text |
| `menuBar` | Menu bar |
| `menuText` | Menu text |
| `menuHover` | Menu hover |
| `menuPopup` | Menu popup |
| `menuPopupBorder` | Menu popup border |
| `menuSeparator` | Menu separator |

### Toolbars

| Role | Shown as |
|---|---|
| `toolbar` | Toolbar |
| `toolbarHover` | Toolbar button hover |
| `toolbarPressed` | Toolbar button pressed |
| `toolbarSeparator` | Toolbar separator |

### Tool windows

| Role | Shown as |
|---|---|
| `panel` | Tool window background |
| `panelText` | Tool window text |
| `panelHeader` | Tool window title |
| `panelHeaderText` | Tool window title text |
| `panelHeaderActive` | Active tool window accent |
| `panelHeaderActiveText` | Active tool window title text |
| `listHover` | List hover |
| `listSelection` | List selection (inactive) |
| `listSelectionActive` | List selection |
| `listSelectionText` | List selection text |

### Document tabs

| Role | Shown as |
|---|---|
| `tabStrip` | Document well |
| `tab` | Tab |
| `tabText` | Tab text |
| `tabHover` | Tab hover |
| `tabActive` | Active tab |
| `tabActiveText` | Active tab text |
| `tabAccent` | Active tab accent |

### Controls

| Role | Shown as |
|---|---|
| `input` | Input background |
| `inputText` | Input text |
| `inputBorder` | Input border |
| `inputFocusBorder` | Input focus border |
| `button` | Button |
| `buttonHover` | Button hover |
| `buttonText` | Button text |
| `buttonPrimary` | Primary button |
| `buttonPrimaryText` | Primary button text |
| `scrollTrack` | Scroll bar track |
| `scrollThumb` | Scroll bar thumb |
| `scrollThumbHover` | Scroll bar thumb hover |
| `tooltip` | Tooltip |
| `tooltipText` | Tooltip text |

### Status bar

| Role | Shown as |
|---|---|
| `statusBar` | Status bar |
| `statusBarText` | Status bar text |
| `statusBarDebug` | Status bar (debugging) |
| `statusBarIdle` | Status bar (no solution) |

### Editor

| Role | Shown as |
|---|---|
| `editor.background` | Background |
| `editor.text` | Plain text |
| `editor.gutter` | Line number margin |
| `editor.indicatorMargin` | Indicator margin |
| `editor.lineNumber` | Line numbers |
| `editor.lineNumberActive` | Current line number |
| `editor.currentLine` | Current line fill |
| `editor.currentLineBorder` | Current line border |
| `editor.selection` | Selection |
| `editor.selectionInactive` | Inactive selection |
| `editor.bracketMatch` | Brace matching |
| `editor.findMatch` | Find match |
| `editor.wordHighlight` | Highlighted references |
| `editor.whitespace` | Visible whitespace |
| `editor.indentGuide` | Indent guides |
| `editor.foldMarker` | Outlining markers |
| `editor.breakpoint` | Breakpoint glyph |
| `editor.breakpointLine` | Breakpoint line |
| `editor.debugLine` | Current statement |
| `editor.errorSquiggle` | Error squiggle |
| `editor.warningSquiggle` | Warning squiggle |
| `editor.infoSquiggle` | Suggestion squiggle |
| `editor.completion` | Completion list |
| `editor.completionSelected` | Completion selection |

### Syntax

| Role | Shown as |
|---|---|
| `syntax.plain` | Identifier |
| `syntax.keyword` | Keyword |
| `syntax.control` | Control keyword |
| `syntax.type` | Type / class |
| `syntax.namespace` | Namespace |
| `syntax.function` | Function |
| `syntax.string` | String |
| `syntax.char` | Character literal |
| `syntax.escape` | String escape |
| `syntax.number` | Number |
| `syntax.comment` | Comment |
| `syntax.docComment` | Doc comment |
| `syntax.preprocessor` | Preprocessor directive |
| `syntax.includePath` | Include path |
| `syntax.macro` | Macro |
| `syntax.operator` | Operator |