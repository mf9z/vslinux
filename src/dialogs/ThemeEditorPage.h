#pragma once

#include "core/Theme.h"

#include <QWidget>

class QCheckBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

// Paints a miniature IDE (title bar, toolbar, solution explorer, editor with
// highlighted code, status bar) from a Theme, so edits are visible instantly
// without restyling the whole application.
class ThemePreview : public QWidget
{
    Q_OBJECT
public:
    explicit ThemePreview(QWidget *parent = nullptr);
    void setTheme(const Theme &t);
    QSize sizeHint() const override { return {520, 300}; }

protected:
    void paintEvent(QPaintEvent *) override;

private:
    Theme m_theme;
};

// Environment > Themes: pick, create, edit, import and export colour themes.
class ThemeEditorPage : public QWidget
{
    Q_OBJECT
public:
    explicit ThemeEditorPage(QWidget *parent = nullptr);

    // Persist edits and activate the selected theme. Returns false on error.
    bool apply(QString *error = nullptr);
    // Drop any live preview (dialog cancelled).
    void revert();

private:
    void reloadList(const QString &select);
    void selectTheme(const QString &name);
    void populateRoles();
    void updateRoleItem(QTreeWidgetItem *it);
    void editColor(QTreeWidgetItem *it);
    void setDirty(bool dirty);
    void refreshPreview();
    bool ensureEditable();
    QString uniqueName(const QString &base) const;

    void duplicateTheme();
    void renameTheme();
    void deleteTheme();
    void importTheme();
    void exportTheme();
    void resetRole();

    QListWidget *m_list;
    QLineEdit *m_filter;
    QTreeWidget *m_roles;
    ThemePreview *m_preview;
    QCheckBox *m_live;
    QLabel *m_info;
    QPushButton *m_rename, *m_delete, *m_reset;

    Theme m_edit;       // fully resolved working copy of the selected theme
    QString m_selected; // theme name in the list
    bool m_dirty = false;
    bool m_previewing = false;
};
