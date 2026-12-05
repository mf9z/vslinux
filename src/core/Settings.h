#pragma once

#include <QObject>
#include <QSettings>
#include <QStringList>
#include <QVariant>

// Thin, typed wrapper around QSettings with a single table of defaults.
// Every write emits changed(key) so live views (editors, panes) can refresh
// without polling.
class Settings : public QObject
{
    Q_OBJECT
public:
    static Settings &instance();

    QVariant value(const QString &key) const;
    void setValue(const QString &key, const QVariant &value);

    // Typed helpers for the hot paths.
    static QString str(const QString &key) { return instance().value(key).toString(); }
    static int integer(const QString &key) { return instance().value(key).toInt(); }
    static bool flag(const QString &key) { return instance().value(key).toBool(); }
    static void set(const QString &key, const QVariant &v) { instance().setValue(key, v); }

    // Most-recently-used lists (solutions, files, project templates).
    QStringList recent(const QString &list) const;
    void pushRecent(const QString &list, const QString &entry, int max = 15);
    void removeRecent(const QString &list, const QString &entry);

    // Raw access for window geometry / dock state blobs.
    QSettings &raw() { return m_settings; }

    // Directory for user data (custom themes etc.), created on demand.
    static QString dataDir();
    static QString themesDir();

    // Picks the first installed font from a preference list.
    static QString defaultMonospaceFont();

signals:
    void changed(const QString &key);

private:
    Settings();
    QSettings m_settings;
};
