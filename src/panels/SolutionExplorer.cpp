#include "SolutionExplorer.h"
#include "ToolWindowHeader.h"

#include "core/IconProvider.h"
#include "project/Solution.h"

#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHeaderView>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QToolBar>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

namespace {

QString fileIcon(const QString &path)
{
    const QString s = QFileInfo(path).suffix().toLower();
    if (s == u"c")
        return QStringLiteral("file-c");
    if (s == u"h" || s == u"hpp" || s == u"hh" || s == u"hxx" || s == u"inl")
        return QStringLiteral("file-h");
    if (s == u"cpp" || s == u"cc" || s == u"cxx")
        return QStringLiteral("file-cpp");
    if (s == u"txt" || s == u"md")
        return QStringLiteral("file-text");
    if (QFileInfo(path).fileName() == u"CMakeLists.txt")
        return QStringLiteral("file-cmake");
    return QStringLiteral("file");
}

const QStringList kFilters = {QStringLiteral("Header Files"), QStringLiteral("Resource Files"),
                              QStringLiteral("Source Files")};

} // namespace

SolutionExplorer::SolutionExplorer(QWidget *parent)
    : QWidget(parent)
{
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);

    QToolBar *tb = ToolWindowHeader::makePaneToolbar(this);
    QAction *home = tb->addAction(tr("Home"));
    IconProvider::bind(home, QStringLiteral("home"));
    connect(home, &QAction::triggered, this, [this] {
        if (m_tree->topLevelItemCount()) {
            m_tree->collapseAll();
            m_tree->topLevelItem(0)->setExpanded(true);
        }
    });
    m_track = tb->addAction(tr("Sync with Active Document"));
    IconProvider::bind(m_track, QStringLiteral("sync"));
    m_track->setCheckable(true);
    m_track->setChecked(true);
    tb->addSeparator();
    QAction *refresh = tb->addAction(tr("Refresh"));
    IconProvider::bind(refresh, QStringLiteral("refresh"));
    connect(refresh, &QAction::triggered, this, &SolutionExplorer::rebuild);
    QAction *collapse = tb->addAction(tr("Collapse All"));
    IconProvider::bind(collapse, QStringLiteral("collapse-all"));
    connect(collapse, &QAction::triggered, this, [this] {
        m_tree->collapseAll();
        if (m_tree->topLevelItemCount())
            m_tree->topLevelItem(0)->setExpanded(true);
    });
    m_showAll = tb->addAction(tr("Show All Files"));
    IconProvider::bind(m_showAll, QStringLiteral("show-all-files"));
    m_showAll->setCheckable(true);
    connect(m_showAll, &QAction::toggled, this, &SolutionExplorer::rebuild);
    tb->addSeparator();
    QAction *props = tb->addAction(tr("Properties"));
    IconProvider::bind(props, QStringLiteral("properties"));
    connect(props, &QAction::triggered, this, [this] {
        QTreeWidgetItem *it = m_tree->currentItem();
        if (it && it->data(0, KindRole).toInt() == KindProject)
            emit actionRequested(QStringLiteral("projectProperties"), it->data(0, ProjectRole).toString(), {});
    });
    v->addWidget(tb);

    m_search = new QLineEdit(this);
    m_search->setPlaceholderText(tr("Search Solution Explorer (Ctrl+;)"));
    m_search->setClearButtonEnabled(true);
    m_search->addAction(IconProvider::icon(QStringLiteral("search")), QLineEdit::TrailingPosition);
    v->addWidget(m_search);
    connect(m_search, &QLineEdit::textChanged, this, &SolutionExplorer::applyFilter);

    m_tree = new QTreeWidget(this);
    m_tree->setHeaderHidden(true);
    m_tree->setUniformRowHeights(true);
    m_tree->setIconSize(QSize(16, 16));
    m_tree->setIndentation(14);
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    m_tree->setEditTriggers(QAbstractItemView::EditKeyPressed);
    m_tree->setExpandsOnDoubleClick(true);
    m_tree->setAnimated(false);
    v->addWidget(m_tree, 1);

    connect(m_tree, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *it) {
        if (it->data(0, KindRole).toInt() == KindFile)
            emit openFileRequested(it->data(0, PathRole).toString());
    });
    connect(m_tree, &QTreeWidget::customContextMenuRequested, this, &SolutionExplorer::showContextMenu);
    connect(m_tree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *it) {
        if (it && !m_rebuilding)
            emit selectionInfo(it->data(0, KindRole).toInt(), it->data(0, ProjectRole).toString(),
                               it->data(0, PathRole).toString());
    });
    connect(m_tree, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *it, int) {
        if (m_rebuilding || it->data(0, KindRole).toInt() != KindFile)
            return;
        const QString oldPath = it->data(0, PathRole).toString();
        const QString newName = it->text(0).trimmed();
        if (newName.isEmpty() || newName == QFileInfo(oldPath).fileName())
            return;
        const QString newPath = QFileInfo(oldPath).absolutePath() + u'/' + newName;
        if (QFile::exists(newPath) || !QFile::rename(oldPath, newPath)) {
            QMessageBox::warning(this, tr("Rename"), tr("Could not rename the file to '%1'.").arg(newName));
            rebuild();
            return;
        }
        if (m_solution)
            for (const auto &p : m_solution->projects())
                for (ProjectFile &pf : p->files)
                    if (p->absolutePath(pf.path) == oldPath)
                        pf.path = p->relativePath(newPath);
        if (m_solution) {
            m_solution->save();
            m_solution->notifyChanged();
        }
    });
}

void SolutionExplorer::setSolution(Solution *solution)
{
    if (m_solution)
        disconnect(m_solution, nullptr, this, nullptr);
    m_solution = solution;
    if (m_solution)
        connect(m_solution, &Solution::changed, this, &SolutionExplorer::rebuild);
    rebuild();
}

void SolutionExplorer::focusSearch()
{
    m_search->setFocus();
    m_search->selectAll();
}

void SolutionExplorer::rebuild()
{
    m_rebuilding = true;
    // Preserve expansion state across rebuilds.
    QSet<QString> expanded;
    std::function<void(QTreeWidgetItem *, const QString &)> collect = [&](QTreeWidgetItem *it, const QString &prefix) {
        const QString key = prefix + u'/' + it->text(0);
        if (it->isExpanded())
            expanded.insert(key);
        for (int i = 0; i < it->childCount(); ++i)
            collect(it->child(i), key);
    };
    const bool firstBuild = m_tree->topLevelItemCount() == 0;
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i)
        collect(m_tree->topLevelItem(i), {});

    m_tree->setUpdatesEnabled(false);
    m_tree->clear();
    if (m_solution) {
        auto *root = new QTreeWidgetItem(m_tree);
        const int n = int(m_solution->projects().size());
        root->setText(0, m_solution->folderMode ? m_solution->name
                                                : tr("Solution '%1' (%2 of %2 project%3)").arg(m_solution->name).arg(n).arg(n == 1 ? QString() : QStringLiteral("s")));
        root->setIcon(0, IconProvider::icon(m_solution->folderMode ? QStringLiteral("folder-open") : QStringLiteral("solution")));
        root->setData(0, KindRole, KindSolution);
        root->setData(0, PathRole, m_solution->folderMode ? m_solution->directory() : m_solution->filePath);
        if (m_solution->folderMode) {
            const Project *p = m_solution->projects().empty() ? nullptr : m_solution->projects().front().get();
            populateFolder(root, m_solution->directory(), p ? p->name : QString(), 0);
        } else {
            for (const auto &p : m_solution->projects())
                populateProject(root, p.get());
        }
        root->setExpanded(true);
    }
    // Restore expansion (default: expand projects and filters on first load).
    std::function<void(QTreeWidgetItem *, const QString &)> restore = [&](QTreeWidgetItem *it, const QString &prefix) {
        const QString key = prefix + u'/' + it->text(0);
        const int kind = it->data(0, KindRole).toInt();
        if (expanded.contains(key) || (firstBuild && (kind == KindProject || kind == KindFilter || kind == KindSolution)))
            it->setExpanded(true);
        for (int i = 0; i < it->childCount(); ++i)
            restore(it->child(i), key);
    };
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i)
        restore(m_tree->topLevelItem(i), {});
    m_tree->setUpdatesEnabled(true);
    m_rebuilding = false;
    if (!m_search->text().isEmpty())
        applyFilter(m_search->text());
}

void SolutionExplorer::populateProject(QTreeWidgetItem *parent, Project *p)
{
    auto *pi = new QTreeWidgetItem(parent);
    pi->setText(0, p->name);
    pi->setIcon(0, IconProvider::icon(p->type == Project::Type::Application
                                          ? (p->language == Project::Language::C ? QStringLiteral("project-c") : QStringLiteral("project-cpp"))
                                          : QStringLiteral("project-lib")));
    pi->setData(0, KindRole, KindProject);
    pi->setData(0, ProjectRole, p->name);
    pi->setData(0, PathRole, p->filePath);
    if (m_solution && m_solution->startup() == p) {
        QFont f = pi->font(0);
        f.setBold(true);
        pi->setFont(0, f);
    }

    auto *refs = new QTreeWidgetItem(pi);
    refs->setText(0, tr("References"));
    refs->setIcon(0, IconProvider::icon(QStringLiteral("references")));
    refs->setData(0, KindRole, KindReferences);
    refs->setData(0, ProjectRole, p->name);
    for (const QString &d : p->dependencies) {
        auto *r = new QTreeWidgetItem(refs);
        r->setText(0, d);
        r->setIcon(0, IconProvider::icon(QStringLiteral("project-lib")));
        r->setData(0, KindRole, KindReference);
        r->setData(0, ProjectRole, p->name);
    }
    for (const QString &l : p->libraries) {
        auto *r = new QTreeWidgetItem(refs);
        r->setText(0, QStringLiteral("lib") + l);
        r->setIcon(0, IconProvider::icon(QStringLiteral("external")));
        r->setData(0, KindRole, KindReference);
        r->setData(0, ProjectRole, p->name);
    }

    if (m_showAll->isChecked()) {
        populateFolder(pi, p->directory(), p->name, 0);
        return;
    }
    auto *ext = new QTreeWidgetItem(pi);
    ext->setText(0, tr("External Dependencies"));
    ext->setIcon(0, IconProvider::icon(QStringLiteral("external")));
    ext->setData(0, KindRole, KindReferences);
    ext->setData(0, ProjectRole, p->name);

    QMap<QString, QTreeWidgetItem *> filters;
    QStringList filterNames = kFilters;
    for (const ProjectFile &f : p->files)
        if (!filterNames.contains(f.filter) && !f.filter.isEmpty())
            filterNames << f.filter;
    for (const QString &fname : std::as_const(filterNames)) {
        auto *fi = new QTreeWidgetItem(pi);
        fi->setText(0, fname);
        fi->setIcon(0, IconProvider::icon(QStringLiteral("filter")));
        fi->setData(0, KindRole, KindFilter);
        fi->setData(0, ProjectRole, p->name);
        fi->setData(0, PathRole, fname);
        filters.insert(fname, fi);
    }
    QVector<ProjectFile> sorted = p->files;
    std::sort(sorted.begin(), sorted.end(), [](const ProjectFile &a, const ProjectFile &b) {
        return QFileInfo(a.path).fileName().compare(QFileInfo(b.path).fileName(), Qt::CaseInsensitive) < 0;
    });
    for (const ProjectFile &f : std::as_const(sorted)) {
        QTreeWidgetItem *parentItem = filters.value(f.filter.isEmpty() ? Project::filterForFile(f.path) : f.filter, pi);
        auto *fi = new QTreeWidgetItem(parentItem);
        const QString abs = p->absolutePath(f.path);
        fi->setText(0, QFileInfo(f.path).fileName());
        fi->setIcon(0, IconProvider::icon(fileIcon(abs)));
        fi->setData(0, KindRole, KindFile);
        fi->setData(0, PathRole, abs);
        fi->setData(0, ProjectRole, p->name);
        fi->setToolTip(0, abs);
        fi->setFlags(fi->flags() | Qt::ItemIsEditable);
        if (!QFileInfo::exists(abs))
            fi->setForeground(0, QColor(0xE5, 0x14, 0x00));
    }
}

void SolutionExplorer::populateFolder(QTreeWidgetItem *parent, const QString &dir, const QString &project, int depth)
{
    if (depth > 12)
        return;
    QDir d(dir);
    const auto entries = d.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot, QDir::DirsFirst | QDir::Name | QDir::IgnoreCase);
    for (const QFileInfo &fi : entries) {
        if (fi.fileName().startsWith(u'.'))
            continue;
        auto *it = new QTreeWidgetItem(parent);
        it->setText(0, fi.fileName());
        it->setData(0, PathRole, fi.absoluteFilePath());
        it->setData(0, ProjectRole, project);
        if (fi.isDir()) {
            it->setIcon(0, IconProvider::icon(QStringLiteral("folder")));
            it->setData(0, KindRole, KindFolder);
            if (fi.fileName() != u"obj" && fi.fileName() != u"out" && fi.fileName() != u"bin")
                populateFolder(it, fi.absoluteFilePath(), project, depth + 1);
        } else {
            it->setIcon(0, IconProvider::icon(fileIcon(fi.absoluteFilePath())));
            it->setData(0, KindRole, KindFile);
            it->setFlags(it->flags() | Qt::ItemIsEditable);
            it->setToolTip(0, fi.absoluteFilePath());
        }
    }
}

QTreeWidgetItem *SolutionExplorer::findFileItem(QTreeWidgetItem *root, const QString &path) const
{
    if (root->data(0, KindRole).toInt() == KindFile && root->data(0, PathRole).toString() == path)
        return root;
    for (int i = 0; i < root->childCount(); ++i)
        if (QTreeWidgetItem *f = findFileItem(root->child(i), path))
            return f;
    return nullptr;
}

void SolutionExplorer::selectFile(const QString &path)
{
    if (!m_track->isChecked() || path.isEmpty())
        return;
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
        if (QTreeWidgetItem *it = findFileItem(m_tree->topLevelItem(i), path)) {
            for (QTreeWidgetItem *p = it->parent(); p; p = p->parent())
                p->setExpanded(true);
            m_rebuilding = true;
            m_tree->setCurrentItem(it);
            m_rebuilding = false;
            m_tree->scrollToItem(it);
            return;
        }
    }
}

void SolutionExplorer::applyFilter(const QString &text)
{
    std::function<bool(QTreeWidgetItem *)> visit = [&](QTreeWidgetItem *it) {
        bool any = text.isEmpty() || it->text(0).contains(text, Qt::CaseInsensitive);
        bool childMatch = false;
        for (int i = 0; i < it->childCount(); ++i)
            childMatch = visit(it->child(i)) || childMatch;
        const bool show = any || childMatch;
        it->setHidden(!show);
        if (!text.isEmpty() && childMatch)
            it->setExpanded(true);
        return show;
    };
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i)
        visit(m_tree->topLevelItem(i));
}

void SolutionExplorer::renameItem(QTreeWidgetItem *item)
{
    if (item->data(0, KindRole).toInt() == KindFile) {
        m_tree->editItem(item);
        return;
    }
    if (item->data(0, KindRole).toInt() == KindProject && m_solution) {
        Project *p = m_solution->project(item->data(0, ProjectRole).toString());
        bool ok = false;
        const QString name = QInputDialog::getText(this, tr("Rename Project"), tr("New name:"), QLineEdit::Normal, p->name, &ok);
        if (!ok || name.trimmed().isEmpty() || m_solution->project(name))
            return;
        const QString old = p->name;
        p->name = name.trimmed();
        for (const auto &o : m_solution->projects())
            o->dependencies.replaceInStrings(QRegularExpression(QStringLiteral("^") + QRegularExpression::escape(old) + u'$'), p->name);
        if (m_solution->startupProject == old)
            m_solution->startupProject = p->name;
        m_solution->save();
        m_solution->notifyChanged();
    }
}

void SolutionExplorer::deleteItem(QTreeWidgetItem *item)
{
    if (!m_solution || item->data(0, KindRole).toInt() != KindFile)
        return;
    const QString path = item->data(0, PathRole).toString();
    QMessageBox box(QMessageBox::Question, QStringLiteral("Visual Studio Linux"),
                    tr("Choose Remove to remove '%1' from the project.\nChoose Delete to move it to the trash.")
                        .arg(QFileInfo(path).fileName()),
                    QMessageBox::Cancel, this);
    QPushButton *remove = box.addButton(tr("Remove"), QMessageBox::AcceptRole);
    QPushButton *del = box.addButton(tr("Delete"), QMessageBox::DestructiveRole);
    box.exec();
    if (box.clickedButton() != remove && box.clickedButton() != del)
        return;
    for (const auto &p : m_solution->projects())
        p->files.erase(std::remove_if(p->files.begin(), p->files.end(),
                                      [&](const ProjectFile &f) { return p->absolutePath(f.path) == path; }),
                       p->files.end());
    if (box.clickedButton() == del)
        QFile::moveToTrash(path);
    m_solution->save();
    m_solution->notifyChanged();
}

void SolutionExplorer::showContextMenu(const QPoint &pos)
{
    QTreeWidgetItem *it = m_tree->itemAt(pos);
    if (!it)
        return;
    const int kind = it->data(0, KindRole).toInt();
    const QString project = it->data(0, ProjectRole).toString();
    const QString path = it->data(0, PathRole).toString();
    QMenu menu(this);
    auto act = [&](const QString &icon, const QString &text, const QString &action, const QString &shortcut = {}) {
        QAction *a = menu.addAction(icon.isEmpty() ? QIcon() : IconProvider::icon(icon), text);
        if (!shortcut.isEmpty())
            a->setShortcut(QKeySequence(shortcut));
        connect(a, &QAction::triggered, this, [this, action, project, path] { emit actionRequested(action, project, path); });
        return a;
    };
    auto openFolder = [&](const QString &dir) {
        menu.addAction(IconProvider::icon(QStringLiteral("open-folder")), tr("Open Folder in File Explorer"), this,
                       [dir] { QDesktopServices::openUrl(QUrl::fromLocalFile(dir)); });
    };
    switch (kind) {
    case KindSolution:
        if (!m_solution || !m_solution->folderMode) {
            act(QStringLiteral("build"), tr("Build Solution"), QStringLiteral("buildSolution"), QStringLiteral("Ctrl+Shift+B"));
            act(QStringLiteral("rebuild"), tr("Rebuild Solution"), QStringLiteral("rebuildSolution"));
            act(QStringLiteral("clean"), tr("Clean Solution"), QStringLiteral("cleanSolution"));
            menu.addSeparator();
            QMenu *add = menu.addMenu(IconProvider::icon(QStringLiteral("add")), tr("Add"));
            QAction *np = add->addAction(IconProvider::icon(QStringLiteral("new-project")), tr("New Project..."));
            connect(np, &QAction::triggered, this, [this] { emit actionRequested(QStringLiteral("newProject"), {}, {}); });
            QAction *ep = add->addAction(IconProvider::icon(QStringLiteral("open")), tr("Existing Project..."));
            connect(ep, &QAction::triggered, this, [this] { emit actionRequested(QStringLiteral("existingProject"), {}, {}); });
            menu.addSeparator();
        }
        openFolder(m_solution ? m_solution->directory() : QString());
        act(QStringLiteral("terminal"), tr("Open in Terminal"), QStringLiteral("openTerminal"));
        break;
    case KindProject: {
        act(QStringLiteral("build"), tr("Build"), QStringLiteral("build"));
        act(QStringLiteral("rebuild"), tr("Rebuild"), QStringLiteral("rebuild"));
        act(QStringLiteral("clean"), tr("Clean"), QStringLiteral("clean"));
        menu.addSeparator();
        QMenu *add = menu.addMenu(IconProvider::icon(QStringLiteral("add")), tr("Add"));
        QAction *ni = add->addAction(IconProvider::icon(QStringLiteral("new-file")), tr("New Item..."));
        ni->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+A")));
        connect(ni, &QAction::triggered, this, [this, project] { emit actionRequested(QStringLiteral("addNewItem"), project, {}); });
        QAction *ei = add->addAction(IconProvider::icon(QStringLiteral("add-existing")), tr("Existing Item..."));
        ei->setShortcut(QKeySequence(QStringLiteral("Shift+Alt+A")));
        connect(ei, &QAction::triggered, this, [this, project] { emit actionRequested(QStringLiteral("addExistingItem"), project, {}); });
        menu.addSeparator();
        act(QString(), tr("Set as Startup Project"), QStringLiteral("setStartup"));
        menu.addSeparator();
        menu.addAction(IconProvider::icon(QStringLiteral("rename")), tr("Rename"), this, [this, it] { renameItem(it); });
        act(QStringLiteral("delete"), tr("Remove"), QStringLiteral("removeProject"));
        menu.addSeparator();
        openFolder(QFileInfo(path).absolutePath());
        act(QStringLiteral("terminal"), tr("Open in Terminal"), QStringLiteral("openTerminal"));
        menu.addSeparator();
        act(QStringLiteral("properties"), tr("Properties"), QStringLiteral("projectProperties"), QStringLiteral("Alt+Return"));
        break;
    }
    case KindFilter:
        act(QStringLiteral("new-file"), tr("Add New Item..."), QStringLiteral("addNewItem"));
        act(QStringLiteral("add-existing"), tr("Add Existing Item..."), QStringLiteral("addExistingItem"));
        break;
    case KindFile:
        menu.addAction(IconProvider::icon(QStringLiteral("open")), tr("Open"), this, [this, path] { emit openFileRequested(path); });
        if (Project::isCompilable(path))
            act(QStringLiteral("build"), tr("Compile"), QStringLiteral("compileFile"), QStringLiteral("Ctrl+F7"));
        menu.addSeparator();
        menu.addAction(IconProvider::icon(QStringLiteral("rename")), tr("Rename"), this, [this, it] { renameItem(it); });
        menu.addAction(IconProvider::icon(QStringLiteral("delete")), tr("Remove"), this, [this, it] { deleteItem(it); });
        menu.addSeparator();
        menu.addAction(IconProvider::icon(QStringLiteral("copy")), tr("Copy Full Path"), this,
                       [path] { QApplication::clipboard()->setText(path); });
        openFolder(QFileInfo(path).absolutePath());
        break;
    case KindFolder:
        openFolder(path);
        act(QStringLiteral("terminal"), tr("Open in Terminal"), QStringLiteral("openTerminal"));
        break;
    default:
        return;
    }
    menu.exec(m_tree->viewport()->mapToGlobal(pos));
}
