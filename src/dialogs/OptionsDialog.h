#pragma once

#include <QDialog>
#include <functional>
#include <vector>

class QLineEdit;
class QStackedWidget;
class QTreeWidget;
class QTreeWidgetItem;
class QWidget;
class QFormLayout;
class ThemeEditorPage;

// Tools > Options. A searchable category tree on the left (like VS), pages on
// the right. Every control is bound to a Settings key and only written on OK.
class OptionsDialog : public QDialog
{
    Q_OBJECT
public:
    explicit OptionsDialog(QWidget *parent = nullptr, const QString &initialPage = {});

    void accept() override;
    void reject() override;

private:
    QWidget *addPage(const QString &path, const QString &title, QWidget *content = nullptr);
    QFormLayout *formPage(const QString &path, const QString &title);
    void bindCheck(QFormLayout *f, const QString &label, const QString &key);
    void bindLine(QFormLayout *f, const QString &label, const QString &key, const QString &placeholder = {},
                  bool browseFile = false, bool browseDir = false);
    void bindSpin(QFormLayout *f, const QString &label, const QString &key, int min, int max,
                  const QString &special = {});
    void bindCombo(QFormLayout *f, const QString &label, const QString &key, const QStringList &items,
                   const QStringList &values = {});
    void filterTree(const QString &text);

    QLineEdit *m_search;
    QTreeWidget *m_tree;
    QStackedWidget *m_stack;
    ThemeEditorPage *m_themes = nullptr;
    std::vector<std::function<void()>> m_savers;
};
