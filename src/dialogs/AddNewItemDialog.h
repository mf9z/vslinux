#pragma once

#include <QDialog>

class QLabel;
class QLineEdit;
class QListWidget;

class AddNewItemDialog : public QDialog
{
    Q_OBJECT
public:
    AddNewItemDialog(const QString &projectName, const QString &directory, QWidget *parent = nullptr);
    QStringList createdFiles() const { return m_created; }

private:
    void updateName();
    QListWidget *m_list;
    QLabel *m_desc;
    QLineEdit *m_name;
    QLineEdit *m_location;
    QStringList m_created;
    int m_counter = 1;
};
