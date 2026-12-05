#pragma once

#include "panels/FindResults.h"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QLineEdit;

class FindInFilesDialog : public QDialog
{
    Q_OBJECT
public:
    enum class Scope { Solution, CurrentProject, CurrentDocument, OpenDocuments, Folder };

    explicit FindInFilesDialog(const QString &initial, QWidget *parent = nullptr);

    FindQuery query() const;
    Scope scope() const;
    QString folder() const { return m_folder; }
    QStringList fileTypes() const;

private:
    QLineEdit *m_find;
    QComboBox *m_scope;
    QLineEdit *m_types;
    QCheckBox *m_case, *m_word, *m_regex;
    QString m_folder;
};
