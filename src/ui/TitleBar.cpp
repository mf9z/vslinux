#include "TitleBar.h"

#include "core/IconProvider.h"
#include "core/ThemeManager.h"

#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QMouseEvent>
#include <QToolButton>
#include <QWindow>

TitleBar::TitleBar(QMenuBar *menuBar, QWidget *window, bool customFrame)
    : QWidget(window)
    , m_window(window)
    , m_customFrame(customFrame)
{
    setObjectName(QStringLiteral("TitleBar"));
    setAttribute(Qt::WA_StyledBackground);
    auto *h = new QHBoxLayout(this);
    h->setContentsMargins(8, 0, 0, 0);
    h->setSpacing(4);

    m_logo = new QLabel(this);
    m_logo->setPixmap(QIcon(QStringLiteral(":/icons/app/novastudio.svg")).pixmap(QSize(20, 20), devicePixelRatioF()));
    m_logo->setFixedSize(28, 30);
    m_logo->setAlignment(Qt::AlignCenter);
    h->addWidget(m_logo);

    menuBar->setParent(this);
    menuBar->setNativeMenuBar(false);
    menuBar->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);
    h->addWidget(menuBar);
    h->addSpacing(8);

    m_search = new QLineEdit(this);
    m_search->setObjectName(QStringLiteral("TitleSearch"));
    m_search->setPlaceholderText(tr("Search (Ctrl+Q)"));
    m_search->setMinimumWidth(160);
    m_search->setMaximumWidth(260);
    m_search->addAction(IconProvider::icon(QStringLiteral("search")), QLineEdit::LeadingPosition);
    m_search->installEventFilter(this);
    h->addWidget(m_search, 1);
    h->addSpacing(8);

    m_solution = new QLabel(this);
    m_solution->setObjectName(QStringLiteral("SolutionBadge"));
    m_solution->hide();
    h->addWidget(m_solution);
    h->addStretch(1);

    if (customFrame) {
        auto mk = [this](const QString &, const char *name) {
            auto *b = new QToolButton(this);
            b->setObjectName(QString::fromLatin1(name));
            b->setIconSize(QSize(12, 12));
            b->setFocusPolicy(Qt::NoFocus);
            return b;
        };
        m_min = mk(QStringLiteral("win-min"), "WinButton");
        m_max = mk(QStringLiteral("win-max"), "WinButton");
        m_close = mk(QStringLiteral("win-close"), "WinClose");
        m_min->setToolTip(tr("Minimize"));
        m_close->setToolTip(tr("Close"));
        h->addWidget(m_min);
        h->addWidget(m_max);
        h->addWidget(m_close);
        connect(m_min, &QToolButton::clicked, m_window, &QWidget::showMinimized);
        connect(m_max, &QToolButton::clicked, this, &TitleBar::toggleMaximized);
        connect(m_close, &QToolButton::clicked, m_window, &QWidget::close);
        m_window->installEventFilter(this);
        updateMaxButton();
        connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, &TitleBar::updateMaxButton);
    }
    setFixedHeight(32);
}

void TitleBar::setSolutionName(const QString &name)
{
    m_solution->setText(name);
    m_solution->setVisible(!name.isEmpty());
}

void TitleBar::toggleMaximized()
{
    if (m_window->isMaximized())
        m_window->showNormal();
    else
        m_window->showMaximized();
}

void TitleBar::updateMaxButton()
{
    if (!m_max)
        return;
    // Caption glyphs use the title bar text colour, not the tool window icon
    // colour (they differ in e.g. the Blue theme).
    const QColor c = ThemeManager::instance().color(QStringLiteral("titleBarText"));
    const bool maxed = m_window->isMaximized();
    m_min->setIcon(IconProvider::tinted(QStringLiteral("win-min"), c));
    m_max->setIcon(IconProvider::tinted(maxed ? QStringLiteral("win-restore") : QStringLiteral("win-max"), c));
    m_close->setIcon(IconProvider::tinted(QStringLiteral("win-close"), c));
    m_max->setToolTip(maxed ? tr("Restore Down") : tr("Maximize"));
}

void TitleBar::mousePressEvent(QMouseEvent *e)
{
    if (m_customFrame && e->button() == Qt::LeftButton && m_window->windowHandle()) {
        m_window->windowHandle()->startSystemMove();
        e->accept();
        return;
    }
    QWidget::mousePressEvent(e);
}

void TitleBar::mouseDoubleClickEvent(QMouseEvent *e)
{
    if (m_customFrame && e->button() == Qt::LeftButton) {
        toggleMaximized();
        e->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(e);
}

bool TitleBar::eventFilter(QObject *o, QEvent *e)
{
    if (o == m_window && e->type() == QEvent::WindowStateChange)
        updateMaxButton();
    if (o == m_search && (e->type() == QEvent::MouseButtonPress || e->type() == QEvent::FocusIn)) {
        emit searchActivated();
        if (e->type() == QEvent::MouseButtonPress)
            return true;
    }
    return QWidget::eventFilter(o, e);
}
