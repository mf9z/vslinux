#pragma once

#include <QDialog>

class QLineEdit;
class QListWidget;

// The VS 2022-style start window shown at launch: recent items on the left,
// "Get started" actions on the right.
class StartWindow : public QDialog
{
    Q_OBJECT
public:
    enum class Choice { None, OpenRecent, Clone, OpenSolution, OpenFolder, NewProject, Continue };

    explicit StartWindow(QWidget *parent = nullptr);

    Choice choice() const { return m_choice; }
    QString path() const { return m_path; }

    // "Clone a repository" dialog; returns the .nsln or folder to open, or empty.
    static QString runCloneDialog(QWidget *parent);

private:
    void populateRecent(const QString &filter);
    QWidget *makeCard(const QString &icon, const QString &title, const QString &desc, Choice c);
    void doClone();

    QLineEdit *m_search;
    QListWidget *m_recent;
    Choice m_choice = Choice::None;
    QString m_path;
};
