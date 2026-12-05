#pragma once

#include <QHash>
#include <QIcon>
#include <QObject>
#include <QPointer>
#include <QVector>

class QAction;
class QAbstractButton;

// Loads the bundled SVG icons, recolouring the neutral glyph colour to the
// active theme's "icon" role, and caches the result. Actions/buttons bound via
// bind() are refreshed automatically when the theme changes.
class IconProvider : public QObject
{
    Q_OBJECT
public:
    static IconProvider &instance();

    static QIcon icon(const QString &name) { return instance().get(name); }
    static void bind(QAction *action, const QString &name);
    static void bind(QAbstractButton *button, const QString &name);
    QIcon get(const QString &name);
    QPixmap pixmap(const QString &name, int size, qreal dpr = 1.0);
    // An icon with its glyph colour forced to `color` (e.g. on the title bar,
    // whose background differs from tool windows). Not cached.
    static QIcon tinted(const QString &name, const QColor &color);

signals:
    void iconsChanged();

private:
    IconProvider();
    void refresh();

    QHash<QString, QIcon> m_cache;
    QVector<QPair<QPointer<QAction>, QString>> m_actions;
    QVector<QPair<QPointer<QAbstractButton>, QString>> m_buttons;
};
