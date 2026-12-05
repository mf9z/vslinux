#pragma once

#include <QColor>
#include <QHash>
#include <QString>
#include <QStringList>

// One colour entry. Syntax roles may also carry bold/italic.
struct ThemeColor
{
    QColor color;
    bool bold = false;
    bool italic = false;

    QString toString() const;
    static ThemeColor fromString(const QString &s);
    bool operator==(const ThemeColor &o) const
    {
        return color == o.color && bold == o.bold && italic == o.italic;
    }
};

// A colour theme: a flat map of role -> colour, optionally inheriting from
// another theme. Roles are documented in docs/THEMING.md.
class Theme
{
public:
    QString name;
    QString description;
    QString inherits;
    bool dark = true;
    bool builtIn = false;
    QString filePath; // empty for built-in themes
    QHash<QString, ThemeColor> colors;

    QColor color(const QString &role) const { return colors.value(role).color; }
    ThemeColor entry(const QString &role) const { return colors.value(role); }

    bool loadFromJson(const QByteArray &json, QString *error = nullptr);
    QByteArray toJson() const;

    // Overlay `this` on top of `base` (fills roles missing from this theme).
    void resolveAgainst(const Theme &base);

    // Every role the IDE understands, grouped for the theme editor.
    struct RoleInfo
    {
        const char *key;
        const char *label;
        const char *group;
    };
    static const QList<RoleInfo> &roles();
};
