#pragma once

#include <QWidget>

class QLabel;
class QLineEdit;
class QMenuBar;
class QToolButton;

// The VS 2022 title bar: app logo, the menu bar inline, a "Search (Ctrl+Q)"
// box, the solution name badge and caption buttons. Used as the main
// window's menu widget; when the custom frame is off the caption buttons are
// hidden and the native frame is used.
class TitleBar : public QWidget
{
    Q_OBJECT
public:
    TitleBar(QMenuBar *menuBar, QWidget *window, bool customFrame);

    void setSolutionName(const QString &name);
    QLineEdit *searchBox() const { return m_search; }
    bool customFrame() const { return m_customFrame; }

signals:
    void searchActivated();

protected:
    void mousePressEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    void updateMaxButton();
    void toggleMaximized();

    QWidget *m_window;
    bool m_customFrame;
    QLabel *m_logo;
    QLineEdit *m_search;
    QLabel *m_solution;
    QToolButton *m_min = nullptr, *m_max = nullptr, *m_close = nullptr;
};
