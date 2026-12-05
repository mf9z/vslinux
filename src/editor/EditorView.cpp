#include "EditorView.h"
#include "CodeEditor.h"
#include "FindBar.h"

#include "build/LiveAnalyzer.h"
#include "core/IconProvider.h"
#include "core/Settings.h"

#include <QComboBox>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTextBlock>
#include <QToolButton>
#include <QVBoxLayout>

std::function<QStringList(const QString &)> EditorView::flagsProvider;

EditorView::EditorView(QWidget *parent)
    : QWidget(parent)
{
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);

    // Navigation bar: project | scope | member
    m_navBar = new QWidget(this);
    m_navBar->setObjectName(QStringLiteral("NavigationBar"));
    m_navBar->setAttribute(Qt::WA_StyledBackground);
    auto *nav = new QHBoxLayout(m_navBar);
    nav->setContentsMargins(0, 0, 0, 0);
    nav->setSpacing(0);
    m_navProject = new QComboBox(m_navBar);
    m_navScope = new QComboBox(m_navBar);
    m_navMember = new QComboBox(m_navBar);
    m_navProject->addItem(IconProvider::icon(QStringLiteral("file")), tr("Miscellaneous Files"));
    m_navScope->addItem(IconProvider::icon(QStringLiteral("namespace")), tr("(Global Scope)"));
    for (QComboBox *c : {m_navProject, m_navScope, m_navMember}) {
        c->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        c->setMinimumContentsLength(12);
        nav->addWidget(c, 1);
    }
    v->addWidget(m_navBar);
    m_navBar->setVisible(Settings::flag(QStringLiteral("editor/navigationBar")));

    m_editor = new CodeEditor(this);
    v->addWidget(m_editor, 1);

    // Footer: zoom | issues | ... | Ln | Ch | SPC | CRLF
    auto *footer = new QWidget(this);
    footer->setObjectName(QStringLiteral("EditorFooter"));
    footer->setAttribute(Qt::WA_StyledBackground);
    auto *f = new QHBoxLayout(footer);
    f->setContentsMargins(2, 0, 6, 0);
    f->setSpacing(2);
    m_zoom = new QComboBox(footer);
    m_zoom->setEditable(true);
    for (int z : {20, 50, 70, 100, 150, 200, 400})
        m_zoom->addItem(QStringLiteral("%1 %").arg(z), z);
    m_zoom->setCurrentText(QStringLiteral("100 %"));
    m_zoom->setFixedWidth(72);
    m_zoom->setFrame(false);
    f->addWidget(m_zoom);
    m_issues = new QToolButton(footer);
    m_issues->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_issues->setAutoRaise(true);
    m_issues->setToolTip(tr("Open the Error List"));
    f->addWidget(m_issues);
    f->addStretch(1);
    auto mk = [&](const QString &t) {
        auto *l = new QLabel(t, footer);
        l->setMinimumWidth(10);
        f->addWidget(l);
        return l;
    };
    m_lnLabel = mk(tr("Ln: 1"));
    m_chLabel = mk(tr("Ch: 1"));
    m_indentLabel = mk(Settings::flag(QStringLiteral("editor/insertSpaces")) ? tr("SPC") : tr("TABS"));
    m_eolLabel = mk(QStringLiteral("LF"));
    m_encLabel = mk(QStringLiteral("UTF-8"));
    m_eolLabel->setCursor(Qt::PointingHandCursor);
    m_eolLabel->setToolTip(tr("Line endings (click to change)"));
    m_eolLabel->installEventFilter(this);
    v->addWidget(footer);

    m_findBar = new FindBar(m_editor, this);

    connect(m_editor, &CodeEditor::cursorInfoChanged, this, [this](int line, int col, int ch) {
        m_lnLabel->setText(tr("Ln: %1").arg(line));
        m_chLabel->setText(tr("Ch: %1").arg(ch));
        Q_UNUSED(col)
        if (!m_updatingNav && !m_navEntries.isEmpty()) {
            // Select the enclosing member in the navigation bar.
            int best = -1;
            for (int i = 0; i < m_navEntries.size(); ++i)
                if (!m_navEntries[i].isScope && m_navEntries[i].line <= line)
                    best = i;
            m_updatingNav = true;
            int memberIdx = 0, k = 0;
            for (int i = 0; i < m_navEntries.size(); ++i) {
                if (m_navEntries[i].isScope)
                    continue;
                if (i == best)
                    memberIdx = k;
                ++k;
            }
            if (best >= 0)
                m_navMember->setCurrentIndex(memberIdx);
            m_updatingNav = false;
        }
        emit cursorInfoChanged(line, col, ch);
    });
    connect(m_editor, &CodeEditor::zoomChanged, this, [this](int z) {
        m_zoom->setCurrentText(QStringLiteral("%1 %").arg(z));
    });
    connect(m_zoom, &QComboBox::textActivated, this, [this](const QString &t) {
        bool ok = false;
        const int z = QString(t).remove(u'%').trimmed().toInt(&ok);
        if (ok)
            m_editor->setZoomPercent(z);
    });
    connect(m_editor->document(), &QTextDocument::modificationChanged, this, &EditorView::modificationChanged);
    connect(m_issues, &QToolButton::clicked, this, &EditorView::showErrorListRequested);
    connect(m_navMember, &QComboBox::activated, this, [this](int idx) {
        const int line = m_navMember->itemData(idx).toInt();
        if (line > 0)
            m_editor->goToLine(line);
    });
    connect(m_navScope, &QComboBox::activated, this, [this](int idx) {
        const int line = m_navScope->itemData(idx).toInt();
        if (line > 0)
            m_editor->goToLine(line);
    });

    m_navTimer.setSingleShot(true);
    m_navTimer.setInterval(600);
    connect(&m_navTimer, &QTimer::timeout, this, &EditorView::updateNavigation);
    m_analysisTimer.setSingleShot(true);
    connect(&m_analysisTimer, &QTimer::timeout, this, &EditorView::requestAnalysis);
    connect(m_editor->document(), &QTextDocument::contentsChanged, this, [this] {
        m_navTimer.start();
        if (Settings::flag(QStringLiteral("editor/liveDiagnostics")) && m_editor->isCodeFile()) {
            m_analysisTimer.start(qMax(200, Settings::integer(QStringLiteral("editor/liveDiagnosticsDelay"))));
        }
    });
    connect(&LiveAnalyzer::instance(), &LiveAnalyzer::analyzed, this,
            [this](const QString &file, const QVector<Diagnostic> &diags) {
                if (file != m_path)
                    return;
                m_live = diags;
                refreshDiagnosticsInEditor();
                emit liveDiagnosticsChanged(m_live);
            });
    connect(&Settings::instance(), &Settings::changed, this, [this](const QString &key) {
        if (key == u"editor/navigationBar")
            m_navBar->setVisible(Settings::flag(key));
        else if (key == u"editor/insertSpaces")
            m_indentLabel->setText(Settings::flag(key) ? tr("SPC") : tr("TABS"));
        else if (key == u"editor/liveDiagnostics" && !Settings::flag(key)) {
            m_live.clear();
            refreshDiagnosticsInEditor();
            emit liveDiagnosticsChanged(m_live);
        }
    });
    updateFooterIssues();
}

EditorView::~EditorView() = default;

QString EditorView::displayName() const
{
    return m_path.isEmpty() ? m_untitledName : QFileInfo(m_path).fileName();
}

bool EditorView::isModified() const
{
    return m_editor->document()->isModified();
}

void EditorView::setProjectName(const QString &name)
{
    m_navProject->setItemText(0, name.isEmpty() ? tr("Miscellaneous Files") : name);
    m_navProject->setItemIcon(0, IconProvider::icon(name.isEmpty() ? QStringLiteral("file") : QStringLiteral("project-cpp")));
}

bool EditorView::load(const QString &path, QString *error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = f.errorString();
        return false;
    }
    const QByteArray data = f.readAll();
    m_crlf = data.contains("\r\n");
    QString text = QString::fromUtf8(data);
    if (m_crlf)
        text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    m_path = QFileInfo(path).absoluteFilePath();
    m_editor->setFilePath(m_path);
    {
        // Large files: skip the undo stack while loading.
        m_editor->document()->setUndoRedoEnabled(false);
        m_editor->setPlainText(text);
        m_editor->document()->setUndoRedoEnabled(true);
    }
    m_editor->document()->setModified(false);
    m_eolLabel->setText(m_crlf ? QStringLiteral("CRLF") : QStringLiteral("LF"));
    // Detect tabs vs spaces from content.
    if (text.contains(QStringLiteral("\n\t")))
        m_indentLabel->setText(tr("TABS"));
    m_savedStamp = QFileInfo(m_path).lastModified();
    if (!m_watcher) {
        m_watcher = new QFileSystemWatcher(this);
        connect(m_watcher, &QFileSystemWatcher::fileChanged, this, &EditorView::onExternalChange);
    }
    m_watcher->addPath(m_path);
    updateNavigation();
    if (Settings::flag(QStringLiteral("editor/liveDiagnostics")) && m_editor->isCodeFile())
        m_analysisTimer.start(150);
    return true;
}

bool EditorView::save(QString *error)
{
    if (m_path.isEmpty()) {
        if (error)
            *error = tr("Untitled document");
        return false;
    }
    QSaveFile f(m_path);
    if (!f.open(QIODevice::WriteOnly)) {
        if (error)
            *error = f.errorString();
        return false;
    }
    QString text = m_editor->toPlainText();
    if (m_crlf)
        text.replace(u'\n', QStringLiteral("\r\n"));
    f.write(text.toUtf8());
    if (!f.commit()) {
        if (error)
            *error = f.errorString();
        return false;
    }
    m_ignoreNextChange = true;
    m_savedStamp = QFileInfo(m_path).lastModified();
    m_editor->document()->setModified(false);
    m_editor->markSaved();
    if (m_watcher && !m_watcher->files().contains(m_path))
        m_watcher->addPath(m_path);
    emit saved(m_path);
    return true;
}

bool EditorView::saveAs(const QString &path, QString *error)
{
    if (m_watcher && !m_path.isEmpty())
        m_watcher->removePath(m_path);
    m_path = QFileInfo(path).absoluteFilePath();
    m_editor->setFilePath(m_path);
    if (!m_watcher) {
        m_watcher = new QFileSystemWatcher(this);
        connect(m_watcher, &QFileSystemWatcher::fileChanged, this, &EditorView::onExternalChange);
    }
    return save(error);
}

void EditorView::reload()
{
    if (m_path.isEmpty())
        return;
    const int line = m_editor->currentLine();
    QFile f(m_path);
    if (!f.open(QIODevice::ReadOnly))
        return;
    QString text = QString::fromUtf8(f.readAll());
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    QTextCursor c(m_editor->document());
    c.select(QTextCursor::Document);
    c.insertText(text);
    m_editor->document()->setModified(false);
    m_editor->goToLine(line);
    m_savedStamp = QFileInfo(m_path).lastModified();
}

void EditorView::onExternalChange(const QString &path)
{
    // Editors (and git) often replace files: re-arm the watcher.
    if (QFileInfo::exists(path) && m_watcher && !m_watcher->files().contains(path))
        m_watcher->addPath(path);
    if (m_ignoreNextChange || QFileInfo(path).lastModified() == m_savedStamp) {
        m_ignoreNextChange = false;
        return;
    }
    if (!QFileInfo::exists(path))
        return;
    if (!isModified()) {
        reload();
        return;
    }
    const auto r = QMessageBox::question(this, tr("File Modification Detected"),
                                         tr("%1\n\nThis file has been modified outside of the source editor.\n"
                                            "Do you want to reload it and lose the changes made in the source editor?")
                                             .arg(path));
    if (r == QMessageBox::Yes)
        reload();
    else
        m_savedStamp = QFileInfo(path).lastModified();
}

void EditorView::setBuildDiagnostics(const QVector<Diagnostic> &d)
{
    m_build = d;
    refreshDiagnosticsInEditor();
}

void EditorView::refreshDiagnosticsInEditor()
{
    // Live analysis supersedes build results for squiggles once available.
    const bool liveOn = Settings::flag(QStringLiteral("editor/liveDiagnostics"));
    QVector<Diagnostic> shown = liveOn ? m_live : m_build;
    if (liveOn && m_live.isEmpty() && !isModified())
        shown = m_build;
    m_editor->setDiagnostics(shown);
    updateFooterIssues();
}

void EditorView::updateFooterIssues()
{
    int errors = 0, warnings = 0;
    for (const Diagnostic &d : m_editor->diagnostics()) {
        if (d.severity == Diagnostic::Severity::Error)
            ++errors;
        else if (d.severity == Diagnostic::Severity::Warning)
            ++warnings;
    }
    if (errors == 0 && warnings == 0) {
        m_issues->setIcon(IconProvider::icon(QStringLiteral("ok")));
        m_issues->setText(tr("No issues found"));
    } else {
        m_issues->setIcon(IconProvider::icon(errors ? QStringLiteral("error") : QStringLiteral("warning")));
        QStringList parts;
        if (errors)
            parts << tr("%n error(s)", nullptr, errors);
        if (warnings)
            parts << tr("%n warning(s)", nullptr, warnings);
        m_issues->setText(parts.join(QStringLiteral(", ")));
    }
}

void EditorView::requestAnalysis()
{
    if (m_path.isEmpty() || !m_editor->isCodeFile() || !flagsProvider)
        return;
    QStringList flags = flagsProvider(m_path);
    if (flags.isEmpty())
        return;
    const QString compiler = flags.takeFirst();
    LiveAnalyzer::instance().analyze(m_path, m_editor->toPlainText(), flags, compiler);
}

void EditorView::updateNavigation()
{
    if (!m_editor->isCodeFile())
        return;
    static const QRegularExpression scopeRe(
        QStringLiteral(R"(^\s*(?:template\s*<[^>]*>\s*)?(class|struct|namespace|enum(?:\s+class)?|union)\s+([A-Za-z_]\w*)\s*(?:final\s*)?(?::[^{;]*)?(\{|$))"));
    static const QRegularExpression funcRe(
        QStringLiteral(R"(^\s*(?:[\w:<>,\*&~\[\]]+\s+)*?[\*&]*([A-Za-z_~][\w:~]*)\s*\(([^;{}]*)\)\s*(?:const\s*)?(?:noexcept\s*)?(?:override\s*)?(?:final\s*)?(?:->\s*[\w:<>\*&]+\s*)?(\{.*|$))"));
    static const QSet<QString> notFunctions = {QStringLiteral("if"), QStringLiteral("for"), QStringLiteral("while"),
                                               QStringLiteral("switch"), QStringLiteral("catch"), QStringLiteral("return"),
                                               QStringLiteral("sizeof"), QStringLiteral("else"), QStringLiteral("do")};
    m_navEntries.clear();
    int depth = 0;
    for (QTextBlock b = m_editor->document()->firstBlock(); b.isValid(); b = b.next()) {
        const QString t = b.text();
        if (t.isEmpty() || t.trimmed().startsWith(QLatin1String("//")) || t.trimmed().startsWith(u'#')) {
            continue;
        }
        if (auto m = scopeRe.match(t); m.hasMatch()) {
            m_navEntries.append({m.captured(2), b.blockNumber() + 1, true});
        } else if (auto fm = funcRe.match(t); fm.hasMatch()) {
            const QString name = fm.captured(1);
            const QString tail = fm.captured(3);
            const QTextBlock next = b.next();
            const bool body = tail.startsWith(u'{') || (next.isValid() && next.text().trimmed().startsWith(u'{'));
            if (body && !notFunctions.contains(name) && depth <= 2 && !t.trimmed().startsWith(QLatin1String("return")))
                m_navEntries.append({name + u'(' + fm.captured(2).simplified() + u')', b.blockNumber() + 1, false});
        }
        depth = qMax(0, depth + int(t.count(u'{')) - int(t.count(u'}')));
    }
    m_updatingNav = true;
    m_navScope->clear();
    m_navScope->addItem(IconProvider::icon(QStringLiteral("namespace")), tr("(Global Scope)"), 0);
    m_navMember->clear();
    for (const NavEntry &e : std::as_const(m_navEntries)) {
        if (e.isScope)
            m_navScope->addItem(IconProvider::icon(QStringLiteral("class")), e.name, e.line);
        else
            m_navMember->addItem(IconProvider::icon(QStringLiteral("function")), e.name, e.line);
    }
    m_updatingNav = false;
}

void EditorView::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    if (m_findBar->isVisible())
        m_findBar->reposition();
}

bool EditorView::eventFilter(QObject *o, QEvent *e)
{
    if (o == m_eolLabel && e->type() == QEvent::MouseButtonPress) {
        QMenu menu(this);
        QAction *lf = menu.addAction(QStringLiteral("LF (Unix)"));
        QAction *crlf = menu.addAction(QStringLiteral("CRLF (Windows)"));
        lf->setCheckable(true);
        crlf->setCheckable(true);
        (m_crlf ? crlf : lf)->setChecked(true);
        QAction *chosen = menu.exec(m_eolLabel->mapToGlobal(QPoint(0, -menu.sizeHint().height())));
        if (chosen && (chosen == crlf) != m_crlf) {
            m_crlf = chosen == crlf;
            m_eolLabel->setText(m_crlf ? QStringLiteral("CRLF") : QStringLiteral("LF"));
            m_editor->document()->setModified(true);
        }
        return true;
    }
    return QWidget::eventFilter(o, e);
}
