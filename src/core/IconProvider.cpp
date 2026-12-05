#include "IconProvider.h"
#include "ThemeManager.h"

#include <QAbstractButton>
#include <QAction>
#include <QFile>
#include <QIconEngine>
#include <QPainter>
#include <QSvgRenderer>

namespace {

// Renders a recoloured SVG crisply at any size/DPR (no pre-baked pixmaps).
class SvgIconEngine : public QIconEngine
{
public:
    explicit SvgIconEngine(QByteArray svg)
        : m_svg(std::move(svg))
        , m_renderer(m_svg)
    {
    }

    void paint(QPainter *p, const QRect &rect, QIcon::Mode mode, QIcon::State) override
    {
        if (mode == QIcon::Disabled)
            p->setOpacity(p->opacity() * 0.4);
        m_renderer.render(p, rect);
        if (mode == QIcon::Disabled)
            p->setOpacity(p->opacity() / 0.4);
    }

    QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override
    {
        return scaledPixmap(size, mode, state, 1.0);
    }

    QPixmap scaledPixmap(const QSize &size, QIcon::Mode mode, QIcon::State state, qreal scale) override
    {
        QPixmap pm(size * scale);
        pm.fill(Qt::transparent);
        pm.setDevicePixelRatio(scale);
        {
            QPainter p(&pm);
            p.setRenderHint(QPainter::Antialiasing);
            paint(&p, QRect(QPoint(0, 0), size), mode, state);
        }
        return pm;
    }

    QIconEngine *clone() const override { return new SvgIconEngine(m_svg); }

private:
    QByteArray m_svg;
    QSvgRenderer m_renderer;
};

} // namespace

IconProvider &IconProvider::instance()
{
    static IconProvider p;
    return p;
}

IconProvider::IconProvider()
{
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, &IconProvider::refresh);
}

QIcon IconProvider::get(const QString &name)
{
    auto it = m_cache.constFind(name);
    if (it != m_cache.constEnd())
        return it.value();

    QFile f(QStringLiteral(":/icons/") + name + QStringLiteral(".svg"));
    if (!f.open(QIODevice::ReadOnly))
        return {};
    QByteArray svg = f.readAll();
    const QColor glyph = ThemeManager::instance().color(QStringLiteral("icon"));
    if (glyph.isValid())
        svg.replace("#424242", glyph.name().toLatin1());
    QIcon icon(new SvgIconEngine(svg));
    m_cache.insert(name, icon);
    return icon;
}

QIcon IconProvider::tinted(const QString &name, const QColor &color)
{
    QFile f(QStringLiteral(":/icons/") + name + QStringLiteral(".svg"));
    if (!f.open(QIODevice::ReadOnly))
        return {};
    QByteArray svg = f.readAll();
    svg.replace("#424242", color.name().toLatin1());
    return QIcon(new SvgIconEngine(svg));
}

QPixmap IconProvider::pixmap(const QString &name, int size, qreal dpr)
{
    return get(name).pixmap(QSize(size, size), dpr);
}

namespace {
// Re-binding an object (e.g. a toggle that swaps icons) replaces its entry
// instead of growing the list.
template<typename List, typename T>
void rebind(List &list, T *obj, const QString &name)
{
    for (auto &entry : list)
        if (entry.first == obj) {
            entry.second = name;
            return;
        }
    list.append({obj, name});
}
} // namespace

void IconProvider::bind(QAction *action, const QString &name)
{
    if (!action)
        return;
    action->setIcon(instance().get(name));
    rebind(instance().m_actions, action, name);
}

void IconProvider::bind(QAbstractButton *button, const QString &name)
{
    if (!button)
        return;
    button->setIcon(instance().get(name));
    rebind(instance().m_buttons, button, name);
}

void IconProvider::refresh()
{
    m_cache.clear();
    // Drop dead entries while re-applying.
    auto applyAll = [this](auto &list) {
        for (qsizetype i = list.size() - 1; i >= 0; --i) {
            if (!list[i].first) {
                list.removeAt(i);
                continue;
            }
            list[i].first->setIcon(get(list[i].second));
        }
    };
    applyAll(m_actions);
    applyAll(m_buttons);
    emit iconsChanged();
}
