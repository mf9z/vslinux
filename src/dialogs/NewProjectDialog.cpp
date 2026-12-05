#include "NewProjectDialog.h"

#include "core/IconProvider.h"
#include "core/Settings.h"
#include "project/ProjectTemplates.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QStackedWidget>
#include <QVBoxLayout>

NewProjectDialog::NewProjectDialog(QWidget *parent, const QString &solutionDir)
    : QDialog(parent)
    , m_solutionDir(solutionDir)
{
    setWindowTitle(solutionDir.isEmpty() ? tr("Create a new project") : tr("Add a new project"));
    resize(1000, 660);
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(32, 24, 32, 20);
    m_pages = new QStackedWidget(this);
    root->addWidget(m_pages, 1);

    // ---------------- page 1: pick a template
    auto *pick = new QWidget(m_pages);
    auto *pv = new QHBoxLayout(pick);
    pv->setContentsMargins(0, 0, 0, 0);
    pv->setSpacing(36);
    auto *leftCol = new QVBoxLayout;
    auto *t1 = new QLabel(tr("Create a new project"), pick);
    t1->setObjectName(QStringLiteral("StartTitle"));
    leftCol->addWidget(t1);
    auto *rt = new QLabel(tr("Recent project templates"), pick);
    rt->setObjectName(QStringLiteral("StartSubtitle"));
    leftCol->addWidget(rt);
    m_recentTemplates = new QListWidget(pick);
    m_recentTemplates->setFrameShape(QFrame::NoFrame);
    m_recentTemplates->setIconSize(QSize(24, 24));
    m_recentTemplates->setStyleSheet(QStringLiteral("QListWidget { background: transparent; }"));
    leftCol->addWidget(m_recentTemplates, 1);
    pv->addLayout(leftCol, 2);

    auto *rightCol = new QVBoxLayout;
    m_search = new QLineEdit(pick);
    m_search->setPlaceholderText(tr("Search for templates (Alt+S)"));
    m_search->setClearButtonEnabled(true);
    m_search->addAction(IconProvider::icon(QStringLiteral("search")), QLineEdit::TrailingPosition);
    rightCol->addWidget(m_search);
    auto *filters = new QHBoxLayout;
    m_lang = new QComboBox(pick);
    m_lang->addItems({tr("All languages"), QStringLiteral("C++"), QStringLiteral("C")});
    m_platform = new QComboBox(pick);
    m_platform->addItems({tr("All platforms"), QStringLiteral("Linux")});
    m_type = new QComboBox(pick);
    m_type->addItems({tr("All project types"), tr("Console"), tr("Library")});
    for (QComboBox *c : {m_lang, m_platform, m_type})
        filters->addWidget(c, 1);
    rightCol->addLayout(filters);
    m_templates = new QListWidget(pick);
    m_templates->setObjectName(QStringLiteral("TemplateList"));
    m_templates->setIconSize(QSize(32, 32));
    m_templates->setWordWrap(true);
    m_templates->setSpacing(2);
    rightCol->addWidget(m_templates, 1);
    pv->addLayout(rightCol, 3);
    m_pages->addWidget(pick);

    // ---------------- page 2: configure
    auto *cfg = new QWidget(m_pages);
    auto *cv = new QVBoxLayout(cfg);
    cv->setContentsMargins(0, 0, 0, 0);
    auto *t2 = new QLabel(tr("Configure your new project"), cfg);
    t2->setObjectName(QStringLiteral("StartTitle"));
    cv->addWidget(t2);
    m_cfgTemplate = new QLabel(cfg);
    m_cfgTemplate->setObjectName(QStringLiteral("StartSubtitle"));
    cv->addWidget(m_cfgTemplate);
    cv->addSpacing(14);
    auto *form = new QFormLayout;
    form->setLabelAlignment(Qt::AlignLeft);
    form->setRowWrapPolicy(QFormLayout::WrapAllRows);
    form->setVerticalSpacing(10);
    m_name = new QLineEdit(cfg);
    m_name->setMaximumWidth(560);
    form->addRow(tr("Project name"), m_name);
    auto *locRow = new QHBoxLayout;
    m_location = new QLineEdit(solutionDir.isEmpty() ? Settings::str(QStringLiteral("env/projectsLocation")) : solutionDir, cfg);
    m_location->setMaximumWidth(520);
    auto *browse = new QPushButton(QStringLiteral("..."), cfg);
    browse->setMinimumWidth(30);
    browse->setMaximumWidth(36);
    locRow->addWidget(m_location);
    locRow->addWidget(browse);
    locRow->addStretch();
    form->addRow(tr("Location"), locRow);
    m_solution = new QLineEdit(cfg);
    m_solution->setMaximumWidth(560);
    form->addRow(tr("Solution name"), m_solution);
    m_sameDir = new QCheckBox(tr("Place solution and project in the same directory"), cfg);
    form->addRow(m_sameDir);
    cv->addLayout(form);
    m_hint = new QLabel(cfg);
    m_hint->setObjectName(QStringLiteral("MutedLabel"));
    cv->addWidget(m_hint);
    cv->addStretch(1);
    m_pages->addWidget(cfg);
    if (!solutionDir.isEmpty()) {
        m_solution->setEnabled(false);
        m_sameDir->setEnabled(false);
        m_location->setEnabled(false);
        browse->setEnabled(false);
    }

    // ---------------- buttons
    auto *buttons = new QHBoxLayout;
    buttons->addStretch(1);
    m_back = new QPushButton(tr("Back"), this);
    m_next = new QPushButton(tr("Next"), this);
    m_create = new QPushButton(tr("Create"), this);
    m_next->setProperty("primary", true);
    m_create->setProperty("primary", true);
    buttons->addWidget(m_back);
    buttons->addWidget(m_next);
    buttons->addWidget(m_create);
    root->addLayout(buttons);
    m_back->hide();
    m_create->hide();

    filterTemplates();
    const QStringList recent = Settings::instance().recent(QStringLiteral("templates"));
    for (const QString &id : recent) {
        if (const ProjectTemplate *t = ProjectTemplates::find(id)) {
            auto *it = new QListWidgetItem(IconProvider::icon(t->icon), t->name + QStringLiteral("    ") + t->language, m_recentTemplates);
            it->setData(Qt::UserRole, t->id);
        }
    }
    if (recent.isEmpty()) {
        auto *it = new QListWidgetItem(tr("Your list of recently accessed templates\nwill be displayed here."), m_recentTemplates);
        it->setFlags(Qt::NoItemFlags);
    }

    connect(m_search, &QLineEdit::textChanged, this, &NewProjectDialog::filterTemplates);
    for (QComboBox *c : {m_lang, m_platform, m_type})
        connect(c, &QComboBox::currentIndexChanged, this, &NewProjectDialog::filterTemplates);
    connect(m_templates, &QListWidget::itemActivated, this, &NewProjectDialog::goToConfigure);
    connect(m_recentTemplates, &QListWidget::itemActivated, this, [this](QListWidgetItem *it) {
        const QString id = it->data(Qt::UserRole).toString();
        for (int i = 0; i < m_templates->count(); ++i)
            if (m_templates->item(i)->data(Qt::UserRole).toString() == id)
                m_templates->setCurrentRow(i);
        goToConfigure();
    });
    connect(m_templates, &QListWidget::currentRowChanged, this, [this](int r) { m_next->setEnabled(r >= 0); });
    connect(m_next, &QPushButton::clicked, this, &NewProjectDialog::goToConfigure);
    connect(m_back, &QPushButton::clicked, this, [this] {
        m_pages->setCurrentIndex(0);
        m_back->hide();
        m_create->hide();
        m_next->show();
    });
    connect(m_create, &QPushButton::clicked, this, &NewProjectDialog::create);
    connect(browse, &QPushButton::clicked, this, [this] {
        const QString d = QFileDialog::getExistingDirectory(this, tr("Project Location"), m_location->text());
        if (!d.isEmpty())
            m_location->setText(d);
    });
    connect(m_name, &QLineEdit::textEdited, this, [this](const QString &t) {
        if (m_solution->property("touched").toBool())
            return;
        m_solution->setText(t);
    });
    connect(m_solution, &QLineEdit::textEdited, this, [this] { m_solution->setProperty("touched", true); });
    for (QLineEdit *e : {m_name, m_location, m_solution})
        connect(e, &QLineEdit::textChanged, this, &NewProjectDialog::updateLocationHint);
    connect(m_sameDir, &QCheckBox::toggled, this, [this](bool on) {
        m_solution->setEnabled(!on && m_solutionDir.isEmpty());
        updateLocationHint();
    });
}

const ProjectTemplate *NewProjectDialog::selectedTemplate() const
{
    QListWidgetItem *it = m_templates->currentItem();
    return it ? ProjectTemplates::find(it->data(Qt::UserRole).toString()) : nullptr;
}

void NewProjectDialog::filterTemplates()
{
    const QString q = m_search->text().trimmed();
    const QString prevId = m_templates->currentItem() ? m_templates->currentItem()->data(Qt::UserRole).toString() : QString();
    m_templates->clear();
    for (const ProjectTemplate &t : ProjectTemplates::all()) {
        if (m_lang->currentIndex() > 0 && t.language != m_lang->currentText())
            continue;
        if (m_type->currentIndex() > 0 && !t.tags.contains(m_type->currentText()))
            continue;
        if (!q.isEmpty() && !t.name.contains(q, Qt::CaseInsensitive) && !t.description.contains(q, Qt::CaseInsensitive)
            && !t.tags.join(u' ').contains(q, Qt::CaseInsensitive))
            continue;
        auto *it = new QListWidgetItem(IconProvider::icon(t.icon),
                                       t.name + u'\n' + t.description + QStringLiteral("\n") + t.tags.join(QStringLiteral("   ·   ")),
                                       m_templates);
        it->setData(Qt::UserRole, t.id);
        it->setSizeHint(QSize(0, 78));
        if (t.id == prevId)
            m_templates->setCurrentItem(it);
    }
    if (!m_templates->currentItem() && m_templates->count())
        m_templates->setCurrentRow(0);
    m_next->setEnabled(m_templates->currentItem() != nullptr);
}

void NewProjectDialog::goToConfigure()
{
    const ProjectTemplate *t = selectedTemplate();
    if (!t)
        return;
    m_cfgTemplate->setText(t->name + QStringLiteral("    ") + t->tags.join(QStringLiteral("   ")));
    if (m_name->text().isEmpty()) {
        // Pick a unique default name like "ConsoleApplication1".
        const QString base = t->type == Project::Type::Application ? QStringLiteral("ConsoleApplication")
                             : t->type == Project::Type::StaticLibrary ? QStringLiteral("StaticLib")
                                                                       : QStringLiteral("SharedLib");
        int n = 1;
        while (QDir(m_location->text() + u'/' + base + QString::number(n)).exists())
            ++n;
        m_name->setText(base + QString::number(n));
        if (!m_solution->property("touched").toBool())
            m_solution->setText(m_name->text());
    }
    m_pages->setCurrentIndex(1);
    m_next->hide();
    m_back->show();
    m_create->show();
    m_create->setDefault(true);
    m_name->setFocus();
    m_name->selectAll();
    updateLocationHint();
}

void NewProjectDialog::updateLocationHint()
{
    QString dir;
    if (!m_solutionDir.isEmpty())
        dir = m_solutionDir + u'/' + m_name->text();
    else if (m_sameDir->isChecked())
        dir = m_location->text() + u'/' + m_name->text();
    else
        dir = m_location->text() + u'/' + m_solution->text() + u'/' + m_name->text();
    m_hint->setText(tr("Project will be created in \"%1\"").arg(QDir::cleanPath(dir)));
    m_create->setEnabled(!m_name->text().trimmed().isEmpty());
}

void NewProjectDialog::create()
{
    const ProjectTemplate *t = selectedTemplate();
    if (!t)
        return;
    const QString name = m_name->text().trimmed();
    static const QRegularExpression valid(QStringLiteral(R"(^[A-Za-z0-9_][A-Za-z0-9_.\- ]*$)"));
    if (!valid.match(name).hasMatch()) {
        QMessageBox::warning(this, windowTitle(), tr("Project name contains invalid characters."));
        return;
    }
    QString err;
    if (!m_solutionDir.isEmpty()) {
        const QString dir = m_solutionDir + u'/' + name;
        if (QDir(dir).exists() && !QDir(dir).isEmpty()) {
            QMessageBox::warning(this, windowTitle(), tr("The directory '%1' already exists.").arg(dir));
            return;
        }
        auto p = ProjectTemplates::createProjectFiles(*t, name, dir, &err);
        if (!p) {
            QMessageBox::warning(this, windowTitle(), err);
            return;
        }
        m_created = p->filePath;
    } else {
        QDir().mkpath(m_location->text());
        m_created = ProjectTemplates::create(*t, name, m_location->text(),
                                             m_solution->text().trimmed().isEmpty() ? name : m_solution->text().trimmed(),
                                             m_sameDir->isChecked(), &err);
        if (m_created.isEmpty()) {
            QMessageBox::warning(this, windowTitle(), err);
            return;
        }
        Settings::set(QStringLiteral("env/projectsLocation"), m_location->text());
    }
    Settings::instance().pushRecent(QStringLiteral("templates"), t->id, 6);
    accept();
}
