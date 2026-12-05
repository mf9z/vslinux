#pragma once

#include <QFrame>
#include <QTextDocument>

class CodeEditor;
class QLabel;
class QLineEdit;
class QToolButton;

// VS-style quick find / replace that floats over the top-right of the editor.
class FindBar : public QFrame
{
    Q_OBJECT
public:
    explicit FindBar(CodeEditor *editor, QWidget *parent);

    void open(bool replace);
    void findNext(bool backwards = false);
    void reposition();

protected:
    void keyPressEvent(QKeyEvent *e) override;

private:
    void updateHighlights();
    void replaceOne();
    void replaceAll();
    QTextDocument::FindFlags flags() const;

    CodeEditor *m_editor;
    QToolButton *m_toggle;
    QLineEdit *m_find;
    QLineEdit *m_replace;
    QToolButton *m_case, *m_word, *m_regex;
    QWidget *m_replaceRow;
    QLabel *m_count;
};
