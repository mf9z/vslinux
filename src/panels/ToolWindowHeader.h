#pragma once

#include <QWidget>

class QDockWidget;
class QLabel;
class QToolBar;
class QToolButton;

// VS-style tool window caption: title on the left, window-position menu and
// close button on the right, highlighted when the tool window has focus.
class ToolWindowHeader : public QWidget
{
    Q_OBJECT
public:
    explicit ToolWindowHeader(QDockWidget *dock);
    void setActive(bool active);

    // Creates a slim, themed toolbar for the top of a pane.
    static QToolBar *makePaneToolbar(QWidget *parent);

protected:
    void mouseDoubleClickEvent(QMouseEvent *e) override;

private:
    QDockWidget *m_dock;
    QLabel *m_title;
    bool m_active = false;
};
