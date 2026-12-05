#include "Settings.h"

#include <QDir>
#include <QFontDatabase>
#include <QHash>
#include <QStandardPaths>

namespace {

const QHash<QString, QVariant> &defaults()
{
    static const QHash<QString, QVariant> table = {
        // Environment
        {QStringLiteral("env/theme"), QStringLiteral("Dark")},
        {QStringLiteral("env/customTitleBar"), true},
        {QStringLiteral("env/showStartWindow"), true},
        {QStringLiteral("env/restoreSession"), true},
        {QStringLiteral("env/uiFontSize"), 0}, // 0 = system default
        {QStringLiteral("env/statusBar"), true},
        {QStringLiteral("env/projectsLocation"), QString(QDir::homePath() + QStringLiteral("/source/repos"))},
        // Text editor
        {QStringLiteral("editor/fontFamily"), QString()},
        {QStringLiteral("editor/fontSize"), 10},
        {QStringLiteral("editor/tabSize"), 4},
        {QStringLiteral("env/checkUpdates"), true},
        {QStringLiteral("env/autoInstallUpdates"), true},
        {QStringLiteral("editor/insertSpaces"), true},
        {QStringLiteral("editor/lineNumbers"), true},
        {QStringLiteral("editor/wordWrap"), false},
        {QStringLiteral("editor/highlightCurrentLine"), true},
        {QStringLiteral("editor/autoBrace"), true},
        {QStringLiteral("editor/showWhitespace"), false},
        {QStringLiteral("editor/indentGuides"), true},
        {QStringLiteral("editor/codeFolding"), true},
        {QStringLiteral("editor/highlightWord"), true},
        {QStringLiteral("editor/navigationBar"), true},
        {QStringLiteral("editor/completion"), true},
        {QStringLiteral("editor/liveDiagnostics"), true},
        {QStringLiteral("editor/liveDiagnosticsDelay"), 900},
        {QStringLiteral("editor/autoSaveOnBuild"), true},
        // Build (GCC)
        {QStringLiteral("build/cc"), QStringLiteral("gcc")},
        {QStringLiteral("build/cxx"), QStringLiteral("g++")},
        {QStringLiteral("build/ar"), QStringLiteral("ar")},
        {QStringLiteral("build/jobs"), 0}, // 0 = number of cores
        {QStringLiteral("build/extraFlags"), QString()},
        {QStringLiteral("build/verbosity"), 1}, // 0 quiet, 1 minimal, 2 detailed
        {QStringLiteral("build/useColorDiagnostics"), false},
        // Debugging (GDB)
        {QStringLiteral("debug/gdb"), QStringLiteral("gdb")},
        {QStringLiteral("debug/terminal"), QStringLiteral("auto")},
        {QStringLiteral("debug/breakOnEntry"), false},
        {QStringLiteral("debug/externalConsole"), true},
        {QStringLiteral("debug/prettyPrinting"), true},
        {QStringLiteral("debug/closeConsoleOnExit"), false},
    };
    return table;
}

} // namespace

Settings &Settings::instance()
{
    static Settings s;
    return s;
}

Settings::Settings()
    : m_settings(QStringLiteral("VisualStudioLinux"), QStringLiteral("VisualStudioLinux"))
{
}

QVariant Settings::value(const QString &key) const
{
    const auto &d = defaults();
    const auto it = d.constFind(key);
    return m_settings.value(key, it == d.constEnd() ? QVariant() : it.value());
}

void Settings::setValue(const QString &key, const QVariant &value)
{
    if (m_settings.value(key) == value && m_settings.contains(key))
        return;
    m_settings.setValue(key, value);
    emit changed(key);
}

QStringList Settings::recent(const QString &list) const
{
    return m_settings.value(QStringLiteral("recent/") + list).toStringList();
}

void Settings::pushRecent(const QString &list, const QString &entry, int max)
{
    QStringList l = recent(list);
    l.removeAll(entry);
    l.prepend(entry);
    while (l.size() > max)
        l.removeLast();
    m_settings.setValue(QStringLiteral("recent/") + list, l);
    emit changed(QStringLiteral("recent/") + list);
}

void Settings::removeRecent(const QString &list, const QString &entry)
{
    QStringList l = recent(list);
    if (l.removeAll(entry)) {
        m_settings.setValue(QStringLiteral("recent/") + list, l);
        emit changed(QStringLiteral("recent/") + list);
    }
}

QString Settings::dataDir()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir;
}

QString Settings::themesDir()
{
    const QString dir = dataDir() + QStringLiteral("/themes");
    QDir().mkpath(dir);
    return dir;
}

QString Settings::defaultMonospaceFont()
{
    static QString cached;
    if (!cached.isEmpty())
        return cached;
    const QStringList preferred = {
        QStringLiteral("Cascadia Mono"), QStringLiteral("Cascadia Code"),
        QStringLiteral("JetBrains Mono"), QStringLiteral("Fira Code"),
        QStringLiteral("Source Code Pro"), QStringLiteral("Hack"),
        QStringLiteral("DejaVu Sans Mono"), QStringLiteral("Liberation Mono"),
        QStringLiteral("Noto Sans Mono"),
    };
    const QStringList families = QFontDatabase::families();
    for (const QString &f : preferred) {
        if (families.contains(f, Qt::CaseInsensitive)) {
            cached = f;
            return cached;
        }
    }
    cached = QFontDatabase::systemFont(QFontDatabase::FixedFont).family();
    return cached;
}
