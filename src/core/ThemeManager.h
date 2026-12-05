#pragma once

#include "Theme.h"

#include <QMap>
#include <QObject>

class QApplication;

// Owns all themes (built-in + user), the active theme, and turns it into a
// QPalette + application stylesheet. Lookups on the hot path go through the
// pre-resolved `current()` theme, so painting never touches JSON.
class ThemeManager : public QObject
{
    Q_OBJECT
public:
    static ThemeManager &instance();

    void loadThemes();
    QStringList themeNames() const;
    bool hasTheme(const QString &name) const { return m_themes.contains(name); }
    Theme theme(const QString &name) const; // resolved (inheritance applied)
    Theme rawTheme(const QString &name) const { return m_themes.value(name); }

    const Theme &current() const { return m_current; }
    QColor color(const QString &role) const { return m_current.color(role); }
    bool isDark() const { return m_current.dark; }

    // Activates a theme and restyles the whole application.
    bool setTheme(const QString &name);
    // Applies an unsaved theme for live preview (Options dialog).
    void preview(const Theme &theme);
    void endPreview();

    // User theme management. Returns false (with message) on failure.
    bool saveUserTheme(const Theme &theme, QString *error = nullptr);
    bool deleteUserTheme(const QString &name, QString *error = nullptr);
    bool importTheme(const QString &path, QString *importedName = nullptr, QString *error = nullptr);
    bool exportTheme(const QString &name, const QString &path, QString *error = nullptr) const;

    static QString buildStyleSheet(const Theme &theme);

signals:
    void themeChanged();
    void themeListChanged();

private:
    ThemeManager() = default;
    void apply(const Theme &resolved);
    Theme resolve(const QString &name, int depth = 0) const;

    QMap<QString, Theme> m_themes; // raw, as loaded
    Theme m_current;
    QString m_currentName;
};
