#include "ToolWindowHeader.h"

#include "core/IconProvider.h"
#include "core/ThemeManager.h"

#include <QDockWidget>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QStyle>
#include <QToolBar>
#include <QToolButton>

namespace {

// The dotted "grip" texture VS 2022 draws between a tool window's title and
// its buttons.
class GripFill : public QWidget
{
public:
    explicit GripFill(QWidget *parent)
        : QWidget(parent)
    {
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setFixedHeight(5);
        setAttribute(Qt::WA_TransparentForMouseEvents);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        QColor c = ThemeManager::instance().color(QStringLiteral("panelHeaderText"));
        c.setAlphaF(0.35);
        for (int y = 0; y < height(); y += 4)
            for (int x = (y / 4 % 2) * 2; x < width(); x += 4)
                p.fillRect(x, y, 1, 1, c);
    }
};

} // namespace

ToolWindowHeader::ToolWindowHeader(QDockWidget *dock)
    : QWidget(dock)
    , m_dock(dock)
{
    setObjectName(QStringLiteral("ToolWindowHeader"));
    setAttribute(Qt::WA_StyledBackground);
    setProperty("active", false);
    auto *h = new QHBoxLayout(this);
    h->setContentsMargins(8, 3, 2, 3);
    h->setSpacing(1);
    m_title = new QLabel(dock->windowTitle(), this);
    h->addWidget(m_title);
    h->addSpacing(6);
    h->addWidget(new GripFill(this), 1, Qt::AlignVCenter);
    h->addSpacing(4);

    auto *menuBtn = new QToolButton(this);
    IconProvider::bind(menuBtn, QStringLiteral("dropdown"));
    menuBtn->setToolTip(tr("Window Position"));
    menuBtn->setIconSize(QSize(12, 12));
    auto *menu = new QMenu(menuBtn);
    menu->addAction(tr("Float"), this, [this] { m_dock->setFloating(true); });
    menu->addAction(tr("Dock"), this, [this] { m_dock->setFloating(false); });
    menu->addSeparator();
    menu->addAction(tr("Hide"), this, [this] { m_dock->hide(); });
    menuBtn->setMenu(menu);
    menuBtn->setPopupMode(QToolButton::InstantPopup);
    menuBtn->setStyleSheet(QStringLiteral("QToolButton::menu-indicator { image: none; }"));
    h->addWidget(menuBtn);

    auto *pin = new QToolButton(this);
    IconProvider::bind(pin, QStringLiteral("pin"));
    pin->setIconSize(QSize(12, 12));
    pin->setToolTip(tr("Float / dock"));
    connect(pin, &QToolButton::clicked, this, [this] { m_dock->setFloating(!m_dock->isFloating()); });
    h->addWidget(pin);

    auto *close = new QToolButton(this);
    IconProvider::bind(close, QStringLiteral("close"));
    close->setIconSize(QSize(12, 12));
    close->setToolTip(tr("Close"));
    connect(close, &QToolButton::clicked, dock, &QDockWidget::hide);
    h->addWidget(close);

    connect(dock, &QDockWidget::windowTitleChanged, m_title, &QLabel::setText);
}

void ToolWindowHeader::setActive(bool active)
{
    if (m_active == active)
        return;
    m_active = active;
    setProperty("active", active);
    style()->unpolish(this);
    style()->polish(this);
    for (QWidget *w : findChildren<QWidget *>()) {
        w->style()->unpolish(w);
        w->style()->polish(w);
    }
}

void ToolWindowHeader::mouseDoubleClickEvent(QMouseEvent *)
{
    m_dock->setFloating(!m_dock->isFloating());
}

QToolBar *ToolWindowHeader::makePaneToolbar(QWidget *parent)
{
    auto *tb = new QToolBar(parent);
    tb->setObjectName(QStringLiteral("PaneToolbar"));
    tb->setIconSize(QSize(16, 16));
    tb->setMovable(false);
    tb->setFloatable(false);
    return tb;
}
