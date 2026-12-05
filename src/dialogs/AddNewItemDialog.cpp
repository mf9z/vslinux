#include "AddNewItemDialog.h"

#include "core/IconProvider.h"
#include "project/ProjectTemplates.h"

#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

AddNewItemDialog::AddNewItemDialog(const QString &projectName, const QString &directory, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Add New Item - %1").arg(projectName));
    resize(860, 560);
    auto *v = new QVBoxLayout(this);
    auto *cols = new QHBoxLayout;
    v->addLayout(cols, 1);

    auto *cats = new QTreeWidget(this);
    cats->setHeaderHidden(true);
    cats->setMaximumWidth(200);
    auto *installed = new QTreeWidgetItem(cats, {tr("Installed")});
    auto *cpp = new QTreeWidgetItem(installed, {tr("C/C++")});
    new QTreeWidgetItem(cpp, {tr("Code")});
    new QTreeWidgetItem(cpp, {tr("Utility")});
    cats->expandAll();
    cats->setCurrentItem(cpp);
    cols->addWidget(cats);

    m_list = new QListWidget(this);
    m_list->setIconSize(QSize(32, 32));
    for (const ItemTemplate &t : ProjectTemplates::items()) {
        auto *it = new QListWidgetItem(IconProvider::icon(t.icon), t.name, m_list);
        it->setData(Qt::UserRole, t.id);
        it->setSizeHint(QSize(0, 40));
    }
    cols->addWidget(m_list, 2);

    m_desc = new QLabel(this);
    m_desc->setWordWrap(true);
    m_desc->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    m_desc->setMinimumWidth(220);
    m_desc->setMaximumWidth(260);
    cols->addWidget(m_desc, 1);

    auto *form = new QFormLayout;
    m_name = new QLineEdit(this);
    form->addRow(tr("Name:"), m_name);
    auto *locRow = new QHBoxLayout;
    m_location = new QLineEdit(directory, this);
    auto *browse = new QPushButton(tr("Browse..."), this);
    locRow->addWidget(m_location);
    locRow->addWidget(browse);
    form->addRow(tr("Location:"), locRow);
    v->addLayout(form);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    QPushButton *add = buttons->addButton(tr("Add"), QDialogButtonBox::AcceptRole);
    add->setDefault(true);
    v->addWidget(buttons);

    connect(m_list, &QListWidget::currentRowChanged, this, &AddNewItemDialog::updateName);
    connect(m_list, &QListWidget::itemActivated, this, [buttons] { emit buttons->accepted(); });
    connect(browse, &QPushButton::clicked, this, [this] {
        const QString d = QFileDialog::getExistingDirectory(this, tr("Location"), m_location->text());
        if (!d.isEmpty())
            m_location->setText(d);
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, this, [this] {
        QListWidgetItem *it = m_list->currentItem();
        if (!it)
            return;
        const QString id = it->data(Qt::UserRole).toString();
        for (const ItemTemplate &t : ProjectTemplates::items()) {
            if (t.id != id)
                continue;
            QString err;
            QDir().mkpath(m_location->text());
            m_created = ProjectTemplates::createItem(t, m_name->text(), m_location->text(), &err);
            if (m_created.isEmpty()) {
                QMessageBox::warning(this, windowTitle(), err);
                return;
            }
            accept();
            return;
        }
    });
    m_list->setCurrentRow(0);
    m_name->setFocus();
}

void AddNewItemDialog::updateName()
{
    QListWidgetItem *it = m_list->currentItem();
    if (!it)
        return;
    const QString id = it->data(Qt::UserRole).toString();
    for (const ItemTemplate &t : ProjectTemplates::items()) {
        if (t.id != id)
            continue;
        m_desc->setText(QStringLiteral("<b>%1</b><br><br>%2").arg(t.name, t.description));
        QString base = t.id == u"class" ? QStringLiteral("Class") : t.id == u"makefile" ? QStringLiteral("Makefile") : QStringLiteral("Source");
        if (t.id == u"h")
            base = QStringLiteral("Header");
        QString name;
        int n = m_counter;
        do {
            name = t.id == u"makefile" ? base : base + QString::number(n++) + (t.extension.isEmpty() ? QString() : u'.' + t.extension);
        } while (QFileInfo::exists(m_location->text() + u'/' + name) && t.id != u"makefile");
        m_name->setText(name);
        m_name->selectAll();
    }
}
