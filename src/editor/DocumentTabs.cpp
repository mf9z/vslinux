#include "DocumentTabs.h"
#include "CodeEditor.h"
#include "EditorView.h"

#include "core/IconProvider.h"

#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QFileDialog>
#include <QFileInfo>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QTabBar>
#include <QToolButton>
#include <QUrl>

namespace {

QString iconForFile(const QString &path)
{
    const QString s = QFileInfo(path).suffix().toLower();
    if (s == u"c")
        return QStringLiteral("file-c");
    if (s == u"h" || s == u"hpp" || s == u"hh" || s == u"hxx")
        return QStringLiteral("file-h");
    if (s == u"cpp" || s == u"cc" || s == u"cxx")
        return QStringLiteral("file-cpp");
    if (s == u"txt" || s == u"md")
        return QStringLiteral("file-text");
    return QStringLiteral("file");
}

} // namespace

DocumentTabs::DocumentTabs(QWidget *parent)
    : QTabWidget(parent)
{
    setObjectName(QStringLiteral("DocumentTabs"));
    setDocumentMode(true);
    setTabsClosable(true);
    setMovable(true);
    setUsesScrollButtons(true);
    setElideMode(Qt::ElideNone);
    tabBar()->setExpanding(false);
    tabBar()->installEventFilter(this);
    tabBar()->setContextMenuPolicy(Qt::CustomContextMenu);
    setIconSize(QSize(14, 14));

    auto *dropdown = new QToolButton(this);
    dropdown->setAutoRaise(true);
    IconProvider::bind(dropdown, QStringLiteral("dropdown"));
    dropdown->setToolTip(tr("Show all open documents"));
    setCornerWidget(dropdown, Qt::TopRightCorner);
    connect(dropdown, &QToolButton::clicked, this, [this, dropdown] {
        QMenu menu(this);
        for (int i = 0; i < count(); ++i) {
            QAction *a = menu.addAction(tabIcon(i), tabText(i));
            a->setCheckable(true);
            a->setChecked(i == currentIndex());
            connect(a, &QAction::triggered, this, [this, i] { setCurrentIndex(i); });
        }
        if (menu.isEmpty())
            menu.addAction(tr("(No open documents)"))->setEnabled(false);
        menu.exec(dropdown->mapToGlobal(QPoint(0, dropdown->height())));
    });

    connect(this, &QTabWidget::tabCloseRequested, this, &DocumentTabs::closeView);
    connect(this, &QTabWidget::currentChanged, this, [this](int) { emit currentViewChanged(currentView()); });
    connect(tabBar(), &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        const int idx = tabBar()->tabAt(pos);
        if (idx >= 0)
            showTabMenu(idx, tabBar()->mapToGlobal(pos));
    });
    connect(&IconProvider::instance(), &IconProvider::iconsChanged, this, [this] {
        for (int i = 0; i < count(); ++i)
            if (auto *v = qobject_cast<EditorView *>(widget(i)))
                setTabIcon(i, IconProvider::icon(iconForFile(v->filePath())));
    });
}

EditorView *DocumentTabs::currentView() const
{
    return qobject_cast<EditorView *>(currentWidget());
}

EditorView *DocumentTabs::viewFor(const QString &path) const
{
    const QString abs = QFileInfo(path).absoluteFilePath();
    for (int i = 0; i < count(); ++i)
        if (auto *v = qobject_cast<EditorView *>(widget(i)); v && v->filePath() == abs)
            return v;
    return nullptr;
}

QVector<EditorView *> DocumentTabs::views() const
{
    QVector<EditorView *> out;
    for (int i = 0; i < count(); ++i)
        if (auto *v = qobject_cast<EditorView *>(widget(i)))
            out.append(v);
    return out;
}

void DocumentTabs::updateTabTitle(EditorView *v)
{
    const int idx = indexOf(v);
    if (idx < 0)
        return;
    setTabText(idx, v->displayName() + (v->isModified() ? QStringLiteral("*") : QString()));
    setTabToolTip(idx, v->isUntitled() ? v->displayName() : v->filePath());
}

EditorView *DocumentTabs::openFile(const QString &path, int line, int column)
{
    if (!m_navigating)
        recordPosition();
    EditorView *v = viewFor(path);
    if (!v) {
        v = new EditorView(this);
        QString err;
        if (!v->load(path, &err)) {
            delete v;
            QMessageBox::warning(this, tr("Open File"), tr("Could not open '%1':\n%2").arg(path, err));
            return nullptr;
        }
        const int idx = addTab(v, IconProvider::icon(iconForFile(path)), v->displayName());
        setTabToolTip(idx, v->filePath());
        connect(v, &EditorView::modificationChanged, this, [this, v] { updateTabTitle(v); });
        connect(v, &EditorView::saved, this, [this, v](const QString &p) {
            updateTabTitle(v);
            emit documentSaved(p);
        });
        emit viewOpened(v);
    }
    setCurrentWidget(v);
    if (line > 0)
        v->editor()->goToLine(line, qMax(1, column));
    v->editor()->setFocus();
    return v;
}

EditorView *DocumentTabs::newUntitled()
{
    auto *v = new EditorView(this);
    v->setUntitledName(tr("Source%1.cpp").arg(m_untitledCounter++));
    addTab(v, IconProvider::icon(QStringLiteral("file-cpp")), v->displayName());
    connect(v, &EditorView::modificationChanged, this, [this, v] { updateTabTitle(v); });
    connect(v, &EditorView::saved, this, [this, v](const QString &p) {
        updateTabTitle(v);
        emit documentSaved(p);
    });
    setCurrentWidget(v);
    v->editor()->setFocus();
    emit viewOpened(v);
    return v;
}

bool DocumentTabs::saveViewAs(EditorView *v)
{
    const QString start = v->isUntitled() ? QDir::homePath() + u'/' + v->displayName() : v->filePath();
    const QString path = QFileDialog::getSaveFileName(this, tr("Save File As"), start,
                                                      tr("C/C++ files (*.cpp *.cc *.cxx *.c *.h *.hpp);;All files (*)"));
    if (path.isEmpty())
        return false;
    QString err;
    if (!v->saveAs(path, &err)) {
        QMessageBox::warning(this, tr("Save"), err);
        return false;
    }
    setTabIcon(indexOf(v), IconProvider::icon(iconForFile(path)));
    updateTabTitle(v);
    return true;
}

bool DocumentTabs::saveView(EditorView *v)
{
    if (!v)
        return false;
    if (v->isUntitled())
        return saveViewAs(v);
    QString err;
    if (!v->save(&err)) {
        QMessageBox::warning(this, tr("Save"), tr("Could not save '%1':\n%2").arg(v->filePath(), err));
        return false;
    }
    return true;
}

bool DocumentTabs::saveAll()
{
    bool ok = true;
    for (EditorView *v : views())
        if (v->isModified())
            ok = saveView(v) && ok;
    return ok;
}

bool DocumentTabs::closeView(int index)
{
    auto *v = qobject_cast<EditorView *>(widget(index));
    if (!v) {
        if (QWidget *w = widget(index)) {
            removeTab(index);
            w->deleteLater();
        }
        return true;
    }
    if (v->isModified()) {
        const auto r = QMessageBox::question(this, QStringLiteral("Visual Studio Linux"),
                                             tr("Save changes to the following items?\n\n%1").arg(v->displayName()),
                                             QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
                                             QMessageBox::Save);
        if (r == QMessageBox::Cancel)
            return false;
        if (r == QMessageBox::Save && !saveView(v))
            return false;
    }
    const QString path = v->filePath();
    removeTab(index);
    v->deleteLater();
    emit viewClosed(path);
    return true;
}

bool DocumentTabs::confirmCloseAll()
{
    QStringList modified;
    for (EditorView *v : views())
        if (v->isModified())
            modified << v->displayName();
    if (modified.isEmpty())
        return true;
    const auto r = QMessageBox::question(this, QStringLiteral("Visual Studio Linux"),
                                         tr("Save changes to the following items?\n\n%1").arg(modified.join(u'\n')),
                                         QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
                                         QMessageBox::Save);
    if (r == QMessageBox::Cancel)
        return false;
    if (r == QMessageBox::Save)
        return saveAll();
    for (EditorView *v : views())
        v->editor()->document()->setModified(false);
    return true;
}

bool DocumentTabs::closeAll(int except)
{
    QWidget *keep = except >= 0 ? widget(except) : nullptr;
    for (int i = count() - 1; i >= 0; --i) {
        if (widget(i) == keep)
            continue;
        if (!closeView(i))
            return false;
    }
    return true;
}

void DocumentTabs::showTabMenu(int index, const QPoint &globalPos)
{
    auto *v = qobject_cast<EditorView *>(widget(index));
    QMenu menu(this);
    menu.addAction(IconProvider::icon(QStringLiteral("save")), tr("Save %1").arg(tabText(index).remove(u'*')),
                   this, [this, v] { saveView(v); });
    menu.addAction(IconProvider::icon(QStringLiteral("close")), tr("Close"), this, [this, index] { closeView(index); });
    menu.addAction(tr("Close All But This"), this, [this, index] { closeAll(index); });
    menu.addAction(tr("Close All Documents"), this, [this] { closeAll(); });
    if (v && !v->isUntitled()) {
        menu.addSeparator();
        menu.addAction(IconProvider::icon(QStringLiteral("copy")), tr("Copy Full Path"), this,
                       [v] { QApplication::clipboard()->setText(v->filePath()); });
        menu.addAction(IconProvider::icon(QStringLiteral("open-folder")), tr("Open Containing Folder"), this, [v] {
            QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(v->filePath()).absolutePath()));
        });
    }
    menu.exec(globalPos);
}

bool DocumentTabs::eventFilter(QObject *o, QEvent *e)
{
    if (o == tabBar() && e->type() == QEvent::MouseButtonRelease) {
        auto *me = static_cast<QMouseEvent *>(e);
        if (me->button() == Qt::MiddleButton) {
            const int idx = tabBar()->tabAt(me->position().toPoint());
            if (idx >= 0) {
                closeView(idx);
                return true;
            }
        }
    }
    return QTabWidget::eventFilter(o, e);
}

void DocumentTabs::recordPosition()
{
    EditorView *v = currentView();
    if (!v || v->isUntitled())
        return;
    const NavPoint p{v->filePath(), v->editor()->currentLine()};
    if (!m_back.isEmpty() && m_back.last().path == p.path && qAbs(m_back.last().line - p.line) < 5)
        return;
    m_back.append(p);
    if (m_back.size() > 100)
        m_back.removeFirst();
    m_forward.clear();
}

void DocumentTabs::navigateBack()
{
    if (m_back.isEmpty())
        return;
    if (EditorView *v = currentView(); v && !v->isUntitled())
        m_forward.append({v->filePath(), v->editor()->currentLine()});
    const NavPoint p = m_back.takeLast();
    m_navigating = true;
    openFile(p.path, p.line);
    m_navigating = false;
}

void DocumentTabs::navigateForward()
{
    if (m_forward.isEmpty())
        return;
    if (EditorView *v = currentView(); v && !v->isUntitled())
        m_back.append({v->filePath(), v->editor()->currentLine()});
    const NavPoint p = m_forward.takeLast();
    m_navigating = true;
    openFile(p.path, p.line);
    m_navigating = false;
}
