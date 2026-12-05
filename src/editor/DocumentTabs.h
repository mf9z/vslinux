#pragma once

#include <QTabWidget>
#include <QVector>

class EditorView;
Q_MOC_INCLUDE("editor/EditorView.h")

// The document well: tabbed editors with VS behaviours (modified marker,
// middle-click close, tab context menu, open-documents dropdown, and
// Ctrl+- / Ctrl+Shift+- navigation history).
class DocumentTabs : public QTabWidget
{
    Q_OBJECT
public:
    explicit DocumentTabs(QWidget *parent = nullptr);

    EditorView *openFile(const QString &path, int line = 0, int column = 0);
    EditorView *newUntitled();
    EditorView *currentView() const;
    EditorView *viewFor(const QString &path) const;
    QVector<EditorView *> views() const;

    bool closeView(int index);
    bool closeAll(int except = -1);
    // Prompts to save modified documents; false if the user cancelled.
    bool confirmCloseAll();
    bool saveView(EditorView *v);
    bool saveViewAs(EditorView *v);
    bool saveAll();

    void navigateBack();
    void navigateForward();
    void recordPosition();

signals:
    void currentViewChanged(EditorView *view);
    void viewOpened(EditorView *view);
    void viewClosed(const QString &path);
    void documentSaved(const QString &path);

protected:
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    void updateTabTitle(EditorView *v);
    void showTabMenu(int index, const QPoint &globalPos);
    struct NavPoint
    {
        QString path;
        int line;
    };
    QVector<NavPoint> m_back, m_forward;
    int m_untitledCounter = 1;
    bool m_navigating = false;
};
