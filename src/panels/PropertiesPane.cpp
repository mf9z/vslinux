#include "PropertiesPane.h"
#include "ToolWindowHeader.h"

#include "core/IconProvider.h"
#include "project/Solution.h"

#include <QActionGroup>
#include <QComboBox>
#include <QDateTime>
#include <QFileInfo>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QMap>
#include <QToolBar>
#include <QTreeWidget>
#include <QVBoxLayout>

PropertiesPane::PropertiesPane(QWidget *parent)
    : QWidget(parent)
{
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);
    m_object = new QComboBox(this);
    m_object->setEnabled(false);
    v->addWidget(m_object);

    QToolBar *tb = ToolWindowHeader::makePaneToolbar(this);
    auto *group = new QActionGroup(this);
    m_categorized = tb->addAction(tr("Categorized"));
    IconProvider::bind(m_categorized, QStringLiteral("categorized"));
    m_alpha = tb->addAction(tr("Alphabetical"));
    IconProvider::bind(m_alpha, QStringLiteral("alphabetical"));
    for (QAction *a : {m_categorized, m_alpha}) {
        a->setCheckable(true);
        group->addAction(a);
    }
    m_categorized->setChecked(true);
    tb->addSeparator();
    QAction *pages = tb->addAction(tr("Property Pages"));
    IconProvider::bind(pages, QStringLiteral("properties"));
    connect(pages, &QAction::triggered, this, [this] {
        if (!m_project.isEmpty())
            emit projectPropertiesRequested(m_project);
    });
    v->addWidget(tb);

    m_grid = new QTreeWidget(this);
    m_grid->setColumnCount(2);
    m_grid->setHeaderHidden(true);
    m_grid->setRootIsDecorated(true);
    m_grid->setIndentation(12);
    m_grid->setUniformRowHeights(true);
    m_grid->header()->setSectionResizeMode(0, QHeaderView::Interactive);
    m_grid->header()->setStretchLastSection(true);
    m_grid->setColumnWidth(0, 140);
    v->addWidget(m_grid, 1);

    auto *descBox = new QWidget(this);
    auto *dv = new QVBoxLayout(descBox);
    dv->setContentsMargins(6, 4, 6, 6);
    m_descTitle = new QLabel(descBox);
    QFont bf = m_descTitle->font();
    bf.setBold(true);
    m_descTitle->setFont(bf);
    m_desc = new QLabel(descBox);
    m_desc->setWordWrap(true);
    m_desc->setObjectName(QStringLiteral("MutedLabel"));
    dv->addWidget(m_descTitle);
    dv->addWidget(m_desc);
    descBox->setMinimumHeight(56);
    v->addWidget(descBox);

    connect(m_grid, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *it) {
        if (!it || it->childCount()) {
            m_descTitle->clear();
            m_desc->clear();
            return;
        }
        m_descTitle->setText(it->text(0));
        m_desc->setText(it->data(0, Qt::UserRole).toString());
    });
    connect(m_categorized, &QAction::toggled, this, [this] {
        populate(m_title, m_type, m_props);
    });
}

void PropertiesPane::populate(const QString &title, const QString &type, const QVector<Prop> &props)
{
    m_props = props;
    m_title = title;
    m_type = type;
    m_object->clear();
    if (!title.isEmpty())
        m_object->addItem(title + u' ' + type);
    m_grid->clear();
    const bool cat = m_categorized->isChecked();
    QMap<QString, QTreeWidgetItem *> cats;
    QVector<Prop> sorted = props;
    if (!cat)
        std::sort(sorted.begin(), sorted.end(), [](const Prop &a, const Prop &b) { return a.name < b.name; });
    for (const Prop &p : std::as_const(sorted)) {
        QTreeWidgetItem *parent = nullptr;
        if (cat) {
            parent = cats.value(p.category);
            if (!parent) {
                parent = new QTreeWidgetItem(m_grid);
                parent->setText(0, p.category);
                QFont f = parent->font(0);
                f.setBold(true);
                parent->setFont(0, f);
                parent->setFirstColumnSpanned(true);
                parent->setExpanded(true);
                cats.insert(p.category, parent);
            }
        }
        auto *it = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(m_grid);
        it->setText(0, p.name);
        it->setText(1, p.value);
        it->setToolTip(1, p.value);
        it->setData(0, Qt::UserRole, p.description);
    }
    m_grid->expandAll();
}

void PropertiesPane::showSolution(const Solution *s)
{
    m_project.clear();
    if (!s) {
        clearProperties();
        return;
    }
    populate(s->name, tr("Solution Properties"),
             {{tr("Misc"), tr("(Name)"), s->name, tr("The name of the solution file.")},
              {tr("Misc"), tr("Active config"), s->configurationNames.value(0) + u'|' + s->platformNames.value(0),
               tr("The active solution configuration and platform.")},
              {tr("Misc"), tr("Path"), s->filePath, tr("The location of the solution file.")},
              {tr("Misc"), tr("Startup project"), s->startup() ? s->startup()->name : QString(),
               tr("The project launched by Start Debugging (F5).")},
              {tr("Misc"), tr("Projects"), QString::number(s->projects().size()), tr("Number of projects.")}});
}

void PropertiesPane::showProject(const Project *p, const QString &solutionDir, const QString &config, const QString &platform)
{
    if (!p) {
        clearProperties();
        return;
    }
    m_project = p->name;
    populate(p->name, tr("Project Properties"),
             {{tr("Misc"), tr("(Name)"), p->name, tr("The name of the project.")},
              {tr("Misc"), tr("Project File"), p->filePath, tr("The location of the project file.")},
              {tr("Misc"), tr("Project Folder"), p->directory(), tr("The folder that contains the project file.")},
              {tr("General"), tr("Configuration Type"), Project::typeName(p->type), tr("Specifies the type of output this configuration generates.")},
              {tr("General"), tr("Language"), p->language == Project::Language::C ? QStringLiteral("C") : QStringLiteral("C++"), tr("The primary language of the project.")},
              {tr("General"), tr("C++ Language Standard"), p->cxxStandard, tr("Passed to g++ as -std=.")},
              {tr("General"), tr("C Language Standard"), p->cStandard, tr("Passed to gcc as -std=.")},
              {tr("General"), tr("Output"), p->targetPath(solutionDir, config, platform), tr("The file produced by the build for the active configuration.")},
              {tr("General"), tr("Source Files"), QString::number(p->sourceFiles().size()), tr("Number of files compiled by this project.")}});
}

void PropertiesPane::showFile(const QString &path, const Project *owner)
{
    m_project = owner ? owner->name : QString();
    const QFileInfo fi(path);
    QString type = Project::isCompilable(path) ? (fi.suffix() == u"c" ? tr("C Compiler") : tr("C/C++ compiler"))
                   : Project::isHeader(path)   ? tr("C/C++ header")
                                               : tr("Does not participate in build");
    populate(fi.fileName(), tr("File Properties"),
             {{tr("Misc"), tr("(Name)"), fi.fileName(), tr("Names the file object.")},
              {tr("Misc"), tr("Full Path"), fi.absoluteFilePath(), tr("Location of the file.")},
              {tr("Misc"), tr("Size"), QLocale().formattedDataSize(fi.size()), tr("Size of the file on disk.")},
              {tr("Misc"), tr("Modified"), QLocale().toString(fi.lastModified(), QLocale::ShortFormat), tr("Last write time.")},
              {tr("Misc"), tr("Read Only"), fi.isWritable() ? tr("False") : tr("True"), tr("Whether the file can be written.")},
              {tr("Advanced"), tr("Item Type"), type, tr("Determines how the file is processed during the build.")},
              {tr("Advanced"), tr("Included In Project"), owner ? tr("True") : tr("False"), tr("Whether the file is part of a project.")}});
}

void PropertiesPane::clearProperties()
{
    m_project.clear();
    populate({}, {}, {});
}
