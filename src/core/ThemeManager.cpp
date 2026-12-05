#include "ThemeManager.h"
#include "Settings.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QPalette>
#include <QStandardPaths>
#include <QStyle>
#include <QStyleFactory>

namespace {

// `@role@` placeholders are substituted with the theme colour in one pass.
const char *const kStyleTemplate = R"QSS(
* { outline: 0; }
QWidget { color: @text@; }
QMainWindow { background: @window@; }
/* Dialogs use the tool-window colours so themes with a coloured frame (Blue) stay readable. */
QDialog { background: @panel@; color: @panelText@; }
QDialog QLabel, QDialog QCheckBox, QDialog QRadioButton { color: @panelText@; }
QMainWindow::separator { background: @window@; width: 5px; height: 5px; }
QToolTip { background: @tooltip@; color: @tooltipText@; border: 1px solid @border@; padding: 3px; }

/* ---------- Title bar & menus ---------- */
#TitleBar { background: @titleBar@; }
#TitleBar QLabel { color: @titleBarText@; }
#TitleSearch { background: @input@; color: @inputText@; border: 1px solid @inputBorder@; border-radius: 4px; padding: 2px 6px; min-height: 18px; }
#TitleSearch:focus { border-color: @inputFocusBorder@; }
#TitleBar #SolutionBadge { background: @input@; border: 1px solid @inputBorder@; border-radius: 4px; padding: 2px 10px; color: @inputText@; }
#WinButton, #WinClose { background: transparent; border: none; min-width: 46px; max-width: 46px; min-height: 30px; }
#WinButton:hover { background: @menuHover@; }
#WinClose:hover { background: #E81123; }
QMenuBar { background: @menuBar@; color: @menuText@; border: none; spacing: 0px; }
QMenuBar::item { background: transparent; padding: 4px 8px; border-radius: 3px; }
QMenuBar::item:selected { background: @menuHover@; }
QMenuBar::item:pressed { background: @menuPopup@; }
QMenu { background: @menuPopup@; color: @menuText@; border: 1px solid @menuPopupBorder@; padding: 3px 2px; }
QMenu::item { padding: 4px 34px 4px 30px; border-radius: 3px; margin: 0 3px; }
QMenu::item:selected { background: @menuHover@; }
QMenu::item:disabled { color: @textDisabled@; }
QMenu::separator { height: 1px; background: @menuSeparator@; margin: 3px 8px 3px 30px; }
QMenu::icon { padding-left: 6px; }
QMenu::right-arrow { width: 8px; height: 8px; }

/* ---------- Toolbars ---------- */
QToolBar { background: @toolbar@; border: none; spacing: 1px; padding: 2px 4px; }
QToolBar::separator { background: @toolbarSeparator@; width: 1px; margin: 4px 4px; }
QToolBar::handle { width: 6px; }
QToolButton { background: transparent; border: 1px solid transparent; border-radius: 3px; padding: 2px; color: @text@; }
QToolButton:hover { background: @toolbarHover@; }
QToolButton:pressed { background: @toolbarPressed@; }
QToolButton:checked { background: @listSelection@; border-color: @inputFocusBorder@; color: @panelText@; }
QToolButton:disabled { color: @textDisabled@; }
QToolButton[popupMode="1"] { padding-right: 12px; }
QToolButton::menu-button { border: none; width: 12px; }
#StartButton { color: @text@; padding: 2px 6px; font-weight: 500; }

/* ---------- Tool windows ---------- */
QDockWidget { color: @panelText@; }
QDockWidget > QWidget { background: @panel@; }
#ToolWindowHeader { background: @panelHeader@; border-top: 2px solid @panelHeader@; }
#ToolWindowHeader QLabel { color: @panelHeaderText@; }
#ToolWindowHeader[active="true"] { border-top: 2px solid @panelHeaderActive@; }
#ToolWindowHeader[active="true"] QLabel { color: @panelHeaderActiveText@; }
#ToolWindowHeader QToolButton { border: none; padding: 1px; }
#PaneToolbar { background: @panel@; border-bottom: 1px solid @border@; }
#PaneToolbar QToolButton { padding: 2px; }
QMainWindow > QTabBar { background: @window@; }
QMainWindow > QTabBar::tab { background: transparent; color: @tabText@; padding: 3px 10px; border: none; border-top: 2px solid transparent; }
QMainWindow > QTabBar::tab:selected { color: @link@; background: @panel@; border-top: 2px solid @link@; }
QMainWindow > QTabBar::tab:hover:!selected { background: @tabHover@; }

/* ---------- Document well ---------- */
#DocumentTabs::pane { border: none; border-top: 2px solid @tabActive@; background: @editor.background@; }
#DocumentTabs > QTabBar { background: @tabStrip@; }
#DocumentTabs > QTabBar::tab { background: @tab@; color: @tabText@; padding: 4px 6px 4px 10px; margin-right: 1px; border: none; min-height: 18px; }
#DocumentTabs > QTabBar::tab:selected { background: @tabActive@; color: @tabActiveText@; }
#DocumentTabs > QTabBar::tab:hover:!selected { background: @tabHover@; }
#DocumentTabs > QTabBar::close-button { image: url(@icon:close@); subcontrol-position: right; margin-left: 4px; }
#DocumentTabs > QTabBar::scroller { width: 20px; }
#EditorFooter { background: @editor.background@; border-top: 1px solid @border@; }
#EditorFooter QLabel, #EditorFooter QToolButton { color: @text@; padding: 0 6px; }
#NavigationBar { background: @panel@; border-bottom: 1px solid @border@; }
#NavigationBar QComboBox { background: @panel@; color: @panelText@; border: 1px solid transparent; border-right: 1px solid @border@; border-radius: 0; }
#NavigationBar QComboBox:hover { border: 1px solid @inputFocusBorder@; }
#FindBar { background: @panel@; border: 1px solid @border@; border-top: none; }
#FindBar QLineEdit { min-width: 210px; }
#FindBarCount { color: @textDisabled@; }

/* ---------- Status bar ---------- */
#StatusBar { background: @statusBar@; color: @statusBarText@; min-height: 22px; }
#StatusBar[mode="debug"] { background: @statusBarDebug@; }
#StatusBar[mode="idle"] { background: @statusBarIdle@; }
#StatusBar QLabel, #StatusBar QToolButton { color: @statusBarText@; background: transparent; padding: 0 6px; border: none; }
#StatusBar QToolButton:hover { background: rgba(255,255,255,40); }
#StatusBar::item { border: none; }

/* ---------- Item views ---------- */
QAbstractItemView { background: @panel@; color: @panelText@; border: none; selection-background-color: @listSelectionActive@; selection-color: @listSelectionText@; alternate-background-color: @panel@; }
QAbstractItemView::item { padding: 1px 2px; }
QAbstractItemView::item:hover { background: @listHover@; }
QAbstractItemView::item:selected:active { background: @listSelectionActive@; color: @listSelectionText@; }
QAbstractItemView::item:selected:!active { background: @listSelection@; color: @panelText@; }
QTreeView { show-decoration-selected: 1; }
QTreeView::branch { background: transparent; }
QTreeView::branch:selected:active { background: @listSelectionActive@; }
QTreeView::branch:selected:!active { background: @listSelection@; }
QTreeView::branch:hover:!selected { background: @listHover@; }
QTreeView::branch:has-children:!has-siblings:closed, QTreeView::branch:closed:has-children:has-siblings { image: url(@icon:expand@); }
QTreeView::branch:open:has-children:!has-siblings, QTreeView::branch:open:has-children:has-siblings { image: url(@icon:collapse@); }
QHeaderView { background: @panel@; border: none; }
QHeaderView::section { background: @panel@; color: @panelText@; border: none; border-right: 1px solid @border@; border-bottom: 1px solid @border@; padding: 3px 6px; }
QHeaderView::section:hover { background: @listHover@; }
QTableView { gridline-color: @border@; }
QTableCornerButton::section { background: @panel@; border: none; }

/* ---------- Inputs ---------- */
QLineEdit, QSpinBox, QDoubleSpinBox, QPlainTextEdit#PlainInput, QTextEdit#PlainInput { background: @input@; color: @inputText@; border: 1px solid @inputBorder@; border-radius: 2px; padding: 3px 4px; selection-background-color: @editor.selection@; }
QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus { border-color: @inputFocusBorder@; }
QLineEdit:disabled { color: @textDisabled@; }
QComboBox { background: @input@; color: @inputText@; border: 1px solid @inputBorder@; border-radius: 2px; padding: 2px 6px; min-height: 18px; }
QComboBox:hover, QComboBox:focus { border-color: @inputFocusBorder@; }
QComboBox::drop-down { border: none; width: 16px; }
QComboBox::down-arrow { image: url(@icon:dropdown@); width: 12px; height: 12px; }
QComboBox QAbstractItemView { background: @menuPopup@; border: 1px solid @menuPopupBorder@; selection-background-color: @menuHover@; selection-color: @menuText@; }
QPushButton { background: @button@; color: @buttonText@; border: 1px solid @inputBorder@; border-radius: 3px; padding: 4px 14px; min-width: 64px; }
QPushButton:hover { background: @buttonHover@; }
QPushButton:pressed { background: @toolbarPressed@; }
QPushButton:default, QPushButton[primary="true"] { background: @buttonPrimary@; color: @buttonPrimaryText@; border-color: @buttonPrimary@; }
QPushButton:disabled { color: @textDisabled@; }
QCheckBox, QRadioButton, QLabel, QGroupBox { color: @text@; background: transparent; }
QCheckBox { spacing: 6px; }
QCheckBox::indicator, QAbstractItemView::indicator { width: 13px; height: 13px; background: @input@; border: 1px solid @inputBorder@; border-radius: 2px; }
QCheckBox::indicator:hover, QAbstractItemView::indicator:hover { border-color: @inputFocusBorder@; }
QCheckBox::indicator:checked, QAbstractItemView::indicator:checked { background: @accent@; border-color: @accent@; image: url(@icon:check@); }
QCheckBox::indicator:disabled { background: @window@; }
QRadioButton::indicator { width: 13px; height: 13px; background: @input@; border: 1px solid @inputBorder@; border-radius: 7px; }
QRadioButton::indicator:checked { background: @accent@; border-color: @accent@; image: url(@icon:radio-dot@); }
QGroupBox { border: 1px solid @border@; border-radius: 3px; margin-top: 10px; padding-top: 6px; }
QGroupBox::title { subcontrol-origin: margin; left: 8px; padding: 0 4px; }
QTabWidget::pane { border: 1px solid @border@; }
QTabBar::tab { background: @tab@; color: @tabText@; padding: 4px 12px; border: none; }
QTabBar::tab:selected { background: @tabActive@; color: @tabActiveText@; }
QSplitter::handle { background: @border@; }
QProgressBar { background: @input@; border: 1px solid @inputBorder@; border-radius: 2px; text-align: center; height: 6px; }
QProgressBar::chunk { background: @accent@; }
a { color: @link@; }

/* ---------- Scroll bars (VS-style slim) ---------- */
QScrollBar:vertical { background: @scrollTrack@; width: 14px; margin: 0; border: none; }
QScrollBar:horizontal { background: @scrollTrack@; height: 14px; margin: 0; border: none; }
QScrollBar::handle:vertical { background: @scrollThumb@; min-height: 24px; margin: 0 4px; border-radius: 0; }
QScrollBar::handle:horizontal { background: @scrollThumb@; min-width: 24px; margin: 4px 0; }
QScrollBar::handle:hover { background: @scrollThumbHover@; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; border: none; background: none; }
QScrollBar::add-page, QScrollBar::sub-page { background: none; }
QAbstractScrollArea::corner { background: @scrollTrack@; }

/* ---------- Start window / dialogs ---------- */
#StartTitle { font-size: 22pt; font-weight: 300; }
#StartSubtitle { font-size: 13pt; }
#StartCard { background: @button@; border: 1px solid transparent; border-radius: 4px; text-align: left; padding: 10px; }
#StartCard:hover { background: @buttonHover@; border-color: @inputFocusBorder@; }
#StartCardTitle { font-size: 11pt; font-weight: 600; }
#StartCardDesc, #MutedLabel, QDialog #StartCardDesc, QDialog #MutedLabel { color: @textDisabled@; }
#LinkButton { background: transparent; border: none; color: @link@; padding: 0; min-width: 0; text-align: left; }
#LinkButton:hover { text-decoration: underline; }
#TemplateList::item { padding: 8px; border-radius: 3px; }
#OptionsTree { background: @panel@; }
#ThemePreview { border: 1px solid @border@; }
)QSS";

// Stylesheet url() images cannot be recoloured at paint time, so write a
// themed copy of the SVG into the cache directory once per colour.
QString themedIconFile(const QString &name, const QColor &glyph)
{
    static QHash<QString, QString> written;
    const QString key = name + glyph.name();
    if (auto it = written.constFind(key); it != written.constEnd())
        return it.value();
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
                        + QStringLiteral("/icons/") + glyph.name().mid(1);
    QDir().mkpath(dir);
    const QString path = dir + u'/' + name + QStringLiteral(".svg");
    QFile in(QStringLiteral(":/icons/") + name + QStringLiteral(".svg"));
    if (in.open(QIODevice::ReadOnly)) {
        QByteArray svg = in.readAll();
        svg.replace("#424242", glyph.name().toLatin1());
        QFile out(path);
        if (out.open(QIODevice::WriteOnly | QIODevice::Truncate))
            out.write(svg);
    }
    written.insert(key, path);
    return path;
}

QString substitute(const QString &tmpl, const Theme &t)
{
    QString out;
    out.reserve(tmpl.size() + tmpl.size() / 4);
    qsizetype i = 0;
    const qsizetype n = tmpl.size();
    while (i < n) {
        const QChar c = tmpl.at(i);
        if (c == u'@') {
            const qsizetype end = tmpl.indexOf(u'@', i + 1);
            if (end > i) {
                const QString role = tmpl.mid(i + 1, end - i - 1);
                if (role.startsWith(QLatin1String("icon:"))) {
                    out += themedIconFile(role.mid(5), t.color(QStringLiteral("icon")));
                    i = end + 1;
                    continue;
                }
                const QColor col = t.color(role);
                out += col.isValid() ? (col.alpha() == 255 ? col.name()
                                                           : QStringLiteral("rgba(%1,%2,%3,%4)")
                                                                 .arg(col.red()).arg(col.green())
                                                                 .arg(col.blue()).arg(col.alpha()))
                                     : QStringLiteral("transparent");
                i = end + 1;
                continue;
            }
        }
        out += c;
        ++i;
    }
    return out;
}

QPalette buildPalette(const Theme &t)
{
    QPalette p;
    auto set = [&](QPalette::ColorRole r, const char *role) { p.setColor(r, t.color(QLatin1String(role))); };
    set(QPalette::Window, "window");
    set(QPalette::WindowText, "text");
    set(QPalette::Base, "input");
    set(QPalette::AlternateBase, "panel");
    set(QPalette::Text, "inputText");
    set(QPalette::Button, "button");
    set(QPalette::ButtonText, "buttonText");
    set(QPalette::Highlight, "listSelectionActive");
    set(QPalette::HighlightedText, "listSelectionText");
    set(QPalette::ToolTipBase, "tooltip");
    set(QPalette::ToolTipText, "tooltipText");
    set(QPalette::Link, "link");
    set(QPalette::BrightText, "text");
    p.setColor(QPalette::PlaceholderText, t.color(QStringLiteral("textDisabled")));
    p.setColor(QPalette::Light, t.color(QStringLiteral("border")).lighter(130));
    p.setColor(QPalette::Midlight, t.color(QStringLiteral("border")));
    p.setColor(QPalette::Mid, t.color(QStringLiteral("border")));
    p.setColor(QPalette::Dark, t.color(QStringLiteral("border")).darker(130));
    p.setColor(QPalette::Shadow, Qt::black);
    for (auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
        p.setColor(QPalette::Disabled, role, t.color(QStringLiteral("textDisabled")));
    return p;
}

} // namespace

ThemeManager &ThemeManager::instance()
{
    static ThemeManager tm;
    return tm;
}

void ThemeManager::loadThemes()
{
    m_themes.clear();
    auto loadDir = [this](const QString &dir, bool builtIn) {
        const QDir d(dir);
        const auto files = d.entryInfoList({QStringLiteral("*.json")}, QDir::Files, QDir::Name);
        for (const QFileInfo &fi : files) {
            QFile f(fi.absoluteFilePath());
            if (!f.open(QIODevice::ReadOnly))
                continue;
            Theme t;
            if (!t.loadFromJson(f.readAll()))
                continue;
            t.builtIn = builtIn;
            t.filePath = builtIn ? QString() : fi.absoluteFilePath();
            // User themes may not shadow built-ins.
            if (!builtIn && m_themes.contains(t.name) && m_themes.value(t.name).builtIn)
                continue;
            m_themes.insert(t.name, t);
        }
    };
    loadDir(QStringLiteral(":/themes"), true);
    loadDir(Settings::themesDir(), false);
    emit themeListChanged();
}

QStringList ThemeManager::themeNames() const
{
    // Built-ins first in a fixed, familiar order, then user themes A-Z.
    static const QStringList order = {QStringLiteral("Dark"), QStringLiteral("Light"),
                                      QStringLiteral("Blue"), QStringLiteral("Midnight Purple"),
                                      QStringLiteral("High Contrast")};
    QStringList out;
    for (const QString &n : order)
        if (m_themes.contains(n))
            out << n;
    for (auto it = m_themes.cbegin(); it != m_themes.cend(); ++it)
        if (!out.contains(it.key()))
            out << it.key();
    return out;
}

Theme ThemeManager::resolve(const QString &name, int depth) const
{
    Theme t = m_themes.value(name);
    if (t.name.isEmpty())
        t = m_themes.value(QStringLiteral("Dark"));
    if (depth > 8)
        return t;
    QString parent = t.inherits;
    if (parent.isEmpty() && t.name != u"Dark" && t.name != u"Light")
        parent = t.dark ? QStringLiteral("Dark") : QStringLiteral("Light");
    if (!parent.isEmpty() && parent != t.name && m_themes.contains(parent))
        t.resolveAgainst(resolve(parent, depth + 1));
    return t;
}

Theme ThemeManager::theme(const QString &name) const
{
    return resolve(name);
}

bool ThemeManager::setTheme(const QString &name)
{
    if (!m_themes.contains(name))
        return false;
    m_currentName = name;
    apply(resolve(name));
    Settings::set(QStringLiteral("env/theme"), name);
    return true;
}

void ThemeManager::preview(const Theme &t)
{
    Theme r = t;
    QString parent = r.inherits.isEmpty() ? (r.dark ? QStringLiteral("Dark") : QStringLiteral("Light"))
                                          : r.inherits;
    if (m_themes.contains(parent) && parent != r.name)
        r.resolveAgainst(resolve(parent));
    apply(r);
}

void ThemeManager::endPreview()
{
    apply(resolve(m_currentName.isEmpty() ? Settings::str(QStringLiteral("env/theme")) : m_currentName));
}

void ThemeManager::apply(const Theme &resolved)
{
    m_current = resolved;
    if (auto *app = qobject_cast<QApplication *>(QCoreApplication::instance())) {
        if (!app->style() || app->style()->name().compare(u"fusion", Qt::CaseInsensitive) != 0)
            app->setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
        app->setPalette(buildPalette(m_current));
        app->setStyleSheet(buildStyleSheet(m_current));
    }
    emit themeChanged();
}

QString ThemeManager::buildStyleSheet(const Theme &theme)
{
    return substitute(QString::fromUtf8(kStyleTemplate), theme);
}

bool ThemeManager::saveUserTheme(const Theme &theme, QString *error)
{
    if (m_themes.contains(theme.name) && m_themes.value(theme.name).builtIn) {
        if (error)
            *error = tr("\"%1\" is a built-in theme. Duplicate it to make changes.").arg(theme.name);
        return false;
    }
    Theme t = theme;
    t.builtIn = false;
    QString safe = t.name;
    for (QChar &c : safe)
        if (!c.isLetterOrNumber() && c != u'-' && c != u'_')
            c = u'_';
    const QString path = t.filePath.isEmpty() ? Settings::themesDir() + u'/' + safe + QStringLiteral(".json")
                                              : t.filePath;
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error)
            *error = f.errorString();
        return false;
    }
    f.write(t.toJson());
    t.filePath = path;
    m_themes.insert(t.name, t);
    emit themeListChanged();
    if (t.name == m_currentName)
        apply(resolve(t.name));
    return true;
}

bool ThemeManager::deleteUserTheme(const QString &name, QString *error)
{
    const Theme t = m_themes.value(name);
    if (t.name.isEmpty() || t.builtIn) {
        if (error)
            *error = tr("Built-in themes cannot be deleted.");
        return false;
    }
    if (!t.filePath.isEmpty() && !QFile::remove(t.filePath) && QFile::exists(t.filePath)) {
        if (error)
            *error = tr("Could not delete %1").arg(t.filePath);
        return false;
    }
    m_themes.remove(name);
    emit themeListChanged();
    if (name == m_currentName)
        setTheme(QStringLiteral("Dark"));
    return true;
}

bool ThemeManager::importTheme(const QString &path, QString *importedName, QString *error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = f.errorString();
        return false;
    }
    Theme t;
    if (!t.loadFromJson(f.readAll(), error))
        return false;
    if (m_themes.contains(t.name) && m_themes.value(t.name).builtIn)
        t.name += QStringLiteral(" (imported)");
    t.filePath.clear();
    if (!saveUserTheme(t, error))
        return false;
    if (importedName)
        *importedName = t.name;
    return true;
}

bool ThemeManager::exportTheme(const QString &name, const QString &path, QString *error) const
{
    // Export fully resolved so the file is self-contained.
    Theme t = resolve(name);
    t.inherits.clear();
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error)
            *error = f.errorString();
        return false;
    }
    f.write(t.toJson());
    return true;
}
