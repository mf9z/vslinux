#include "FindInFilesDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

FindInFilesDialog::FindInFilesDialog(const QString &initial, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Find in Files"));
    resize(520, 260);
    auto *v = new QVBoxLayout(this);
    auto *form = new QFormLayout;
    m_find = new QLineEdit(initial, this);
    form->addRow(tr("Find what:"), m_find);
    m_scope = new QComboBox(this);
    m_scope->addItems({tr("Entire solution"), tr("Current project"), tr("Current document"), tr("All open documents"),
                       tr("Browse for folder...")});
    form->addRow(tr("Look in:"), m_scope);
    m_types = new QLineEdit(QStringLiteral("*.c;*.cpp;*.cc;*.cxx;*.h;*.hpp;*.inl;*.txt"), this);
    form->addRow(tr("File types:"), m_types);
    v->addLayout(form);
    m_case = new QCheckBox(tr("Match case"), this);
    m_word = new QCheckBox(tr("Match whole word"), this);
    m_regex = new QCheckBox(tr("Use regular expressions"), this);
    v->addWidget(m_case);
    v->addWidget(m_word);
    v->addWidget(m_regex);
    v->addStretch();
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    QPushButton *findAll = buttons->addButton(tr("Find All"), QDialogButtonBox::AcceptRole);
    findAll->setDefault(true);
    v->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, [this] {
        if (!m_find->text().isEmpty())
            accept();
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_scope, &QComboBox::activated, this, [this](int idx) {
        if (idx != 4)
            return;
        const QString d = QFileDialog::getExistingDirectory(this, tr("Look in"), m_folder.isEmpty() ? QDir::homePath() : m_folder);
        if (d.isEmpty()) {
            m_scope->setCurrentIndex(0);
            return;
        }
        m_folder = d;
        m_scope->setItemText(4, d);
    });
    m_find->selectAll();
}

FindQuery FindInFilesDialog::query() const
{
    return {m_find->text(), m_case->isChecked(), m_word->isChecked(), m_regex->isChecked()};
}

FindInFilesDialog::Scope FindInFilesDialog::scope() const
{
    return Scope(m_scope->currentIndex());
}

QStringList FindInFilesDialog::fileTypes() const
{
    return m_types->text().split(u';', Qt::SkipEmptyParts);
}
