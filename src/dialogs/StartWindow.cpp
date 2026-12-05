#include "StartWindow.h"

#include "core/IconProvider.h"
#include "core/Settings.h"

#include <QDateTime>
#include <QDialogButtonBox>
#include <QDir>
#include <QDirIterator>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QVBoxLayout>

StartWindow::StartWindow(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("Visual Studio Linux"));
    setWindowIcon(QIcon(QStringLiteral(":/icons/app/vslinux.svg")));
    resize(1000, 640);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(40, 28, 40, 24);
    root->setSpacing(18);

    auto *title = new QLabel(QStringLiteral("Visual Studio Linux"), this);
    title->setObjectName(QStringLiteral("StartTitle"));
    root->addWidget(title);

    auto *cols = new QHBoxLayout;
    cols->setSpacing(48);
    root->addLayout(cols, 1);

    // ---- Open recent
    auto *left = new QVBoxLayout;
    auto *recentTitle = new QLabel(tr("Open recent"), this);
    recentTitle->setObjectName(QStringLiteral("StartSubtitle"));
    left->addWidget(recentTitle);
    m_search = new QLineEdit(this);
    m_search->setPlaceholderText(tr("Search recent (Alt+S)"));
    m_search->addAction(IconProvider::icon(QStringLiteral("search")), QLineEdit::TrailingPosition);
    left->addWidget(m_search);
    m_recent = new QListWidget(this);
    m_recent->setIconSize(QSize(32, 32));
    m_recent->setFrameShape(QFrame::NoFrame);
    m_recent->setContextMenuPolicy(Qt::CustomContextMenu);
    m_recent->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_recent->setTextElideMode(Qt::ElideMiddle);
    m_recent->setStyleSheet(QStringLiteral("QListWidget { background: transparent; } QListWidget::item { padding: 6px; }"));
    left->addWidget(m_recent, 1);
    cols->addLayout(left, 3);

    // ---- Get started
    auto *right = new QVBoxLayout;
    right->setSpacing(10);
    auto *gs = new QLabel(tr("Get started"), this);
    gs->setObjectName(QStringLiteral("StartSubtitle"));
    right->addWidget(gs);
    right->addWidget(makeCard(QStringLiteral("git-clone"), tr("Clone a repository"),
                              tr("Get code from an online repository like GitHub or GitLab"), Choice::Clone));
    right->addWidget(makeCard(QStringLiteral("open"), tr("Open a project or solution"),
                              tr("Open a local Visual Studio Linux project or .nsln file"), Choice::OpenSolution));
    right->addWidget(makeCard(QStringLiteral("open-folder"), tr("Open a local folder"),
                              tr("Navigate and edit code within any folder"), Choice::OpenFolder));
    right->addWidget(makeCard(QStringLiteral("new-project"), tr("Create a new project"),
                              tr("Choose a project template with code scaffolding to get started"), Choice::NewProject));
    auto *cont = new QPushButton(tr("Continue without code →"), this);
    cont->setObjectName(QStringLiteral("LinkButton"));
    cont->setCursor(Qt::PointingHandCursor);
    connect(cont, &QPushButton::clicked, this, [this] {
        m_choice = Choice::Continue;
        accept();
    });
    right->addWidget(cont, 0, Qt::AlignRight);
    right->addStretch(1);
    cols->addLayout(right, 2);

    connect(m_search, &QLineEdit::textChanged, this, &StartWindow::populateRecent);
    connect(m_recent, &QListWidget::itemActivated, this, [this](QListWidgetItem *it) {
        m_path = it->data(Qt::UserRole).toString();
        if (m_path.isEmpty())
            return;
        if (!QFileInfo::exists(m_path)) {
            QMessageBox::warning(this, windowTitle(), tr("'%1' could not be found.").arg(m_path));
            Settings::instance().removeRecent(QStringLiteral("solutions"), m_path);
            populateRecent(m_search->text());
            return;
        }
        m_choice = Choice::OpenRecent;
        accept();
    });
    connect(m_recent, &QListWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        QListWidgetItem *it = m_recent->itemAt(pos);
        if (!it || it->data(Qt::UserRole).toString().isEmpty())
            return;
        QMenu menu(this);
        menu.addAction(tr("Remove from list"), this, [this, it] {
            Settings::instance().removeRecent(QStringLiteral("solutions"), it->data(Qt::UserRole).toString());
            populateRecent(m_search->text());
        });
        menu.exec(m_recent->viewport()->mapToGlobal(pos));
    });
    populateRecent({});
}

QWidget *StartWindow::makeCard(const QString &icon, const QString &title, const QString &desc, Choice c)
{
    auto *card = new QPushButton(this);
    card->setObjectName(QStringLiteral("StartCard"));
    card->setCursor(Qt::PointingHandCursor);
    card->setMinimumHeight(76);
    auto *h = new QHBoxLayout(card);
    h->setContentsMargins(14, 10, 14, 10);
    h->setSpacing(14);
    auto *ic = new QLabel(card);
    ic->setPixmap(IconProvider::instance().pixmap(icon, 32, devicePixelRatioF()));
    ic->setAttribute(Qt::WA_TransparentForMouseEvents);
    h->addWidget(ic, 0, Qt::AlignTop);
    auto *text = new QVBoxLayout;
    text->setSpacing(2);
    auto *t = new QLabel(title, card);
    t->setObjectName(QStringLiteral("StartCardTitle"));
    auto *d = new QLabel(desc, card);
    d->setObjectName(QStringLiteral("StartCardDesc"));
    d->setWordWrap(true);
    for (QLabel *l : {t, d})
        l->setAttribute(Qt::WA_TransparentForMouseEvents);
    text->addWidget(t);
    text->addWidget(d);
    h->addLayout(text, 1);
    connect(card, &QPushButton::clicked, this, [this, c] {
        switch (c) {
        case Choice::Clone:
            doClone();
            return;
        case Choice::OpenSolution: {
            const QString p = QFileDialog::getOpenFileName(this, tr("Open Project/Solution"),
                                                           Settings::str(QStringLiteral("env/projectsLocation")),
                                                           tr("Visual Studio Linux solutions (*.nsln *.nproj);;C/C++ files (*.c *.cpp *.h *.hpp);;All files (*)"));
            if (p.isEmpty())
                return;
            m_path = p;
            break;
        }
        case Choice::OpenFolder: {
            const QString p = QFileDialog::getExistingDirectory(this, tr("Select Folder"), QDir::homePath());
            if (p.isEmpty())
                return;
            m_path = p;
            break;
        }
        default:
            break;
        }
        m_choice = c;
        accept();
    });
    return card;
}

void StartWindow::populateRecent(const QString &filter)
{
    m_recent->clear();
    const QStringList items = Settings::instance().recent(QStringLiteral("solutions"));
    QString lastGroup;
    const QDate today = QDate::currentDate();
    for (const QString &p : items) {
        const QFileInfo fi(p);
        if (!filter.isEmpty() && !fi.fileName().contains(filter, Qt::CaseInsensitive) && !p.contains(filter, Qt::CaseInsensitive))
            continue;
        const QDate d = fi.lastModified().date();
        const QString group = !fi.exists() ? tr("Missing")
                              : d == today ? tr("Today")
                              : d.daysTo(today) <= 7 ? tr("This week")
                              : d.daysTo(today) <= 31 ? tr("This month")
                                                      : tr("Older");
        if (group != lastGroup) {
            auto *header = new QListWidgetItem(group, m_recent);
            header->setFlags(Qt::NoItemFlags);
            QFont f = header->font();
            f.setBold(true);
            header->setFont(f);
            lastGroup = group;
        }
        auto *it = new QListWidgetItem(m_recent);
        it->setIcon(IconProvider::icon(fi.isDir() ? QStringLiteral("folder") : QStringLiteral("solution")));
        it->setText(fi.fileName() + QStringLiteral("\n") + fi.absolutePath() + QStringLiteral("    ")
                    + QLocale().toString(fi.lastModified(), QLocale::ShortFormat));
        it->setData(Qt::UserRole, p);
        it->setToolTip(p);
    }
    if (m_recent->count() == 0) {
        auto *it = new QListWidgetItem(tr("As you use Visual Studio Linux, any projects, folders, or files that you open\nwill show up here for quick access."), m_recent);
        it->setFlags(Qt::NoItemFlags);
    }
}

QString StartWindow::runCloneDialog(QWidget *parent)
{
    QDialog dlg(parent);
    dlg.setWindowTitle(tr("Clone a repository"));
    dlg.resize(560, 220);
    auto *v = new QVBoxLayout(&dlg);
    auto *form = new QFormLayout;
    auto *url = new QLineEdit(&dlg);
    url->setPlaceholderText(QStringLiteral("https://github.com/user/repo.git"));
    auto *pathRow = new QHBoxLayout;
    auto *path = new QLineEdit(Settings::str(QStringLiteral("env/projectsLocation")), &dlg);
    auto *browse = new QPushButton(QStringLiteral("..."), &dlg);
    browse->setMinimumWidth(30);
    browse->setMaximumWidth(36);
    pathRow->addWidget(path);
    pathRow->addWidget(browse);
    form->addRow(tr("Repository location"), url);
    form->addRow(tr("Path"), pathRow);
    v->addLayout(form);
    auto *progress = new QProgressBar(&dlg);
    progress->setRange(0, 0);
    progress->hide();
    auto *status = new QLabel(&dlg);
    status->setObjectName(QStringLiteral("MutedLabel"));
    v->addWidget(progress);
    v->addWidget(status);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, &dlg);
    QPushButton *clone = buttons->addButton(tr("Clone"), QDialogButtonBox::AcceptRole);
    clone->setDefault(true);
    v->addWidget(buttons);
    connect(browse, &QPushButton::clicked, &dlg, [&] {
        const QString d = QFileDialog::getExistingDirectory(&dlg, tr("Select Folder"), path->text());
        if (!d.isEmpty())
            path->setText(d);
    });
    connect(url, &QLineEdit::textChanged, &dlg, [&](const QString &u) {
        QString name = u.section(u'/', -1).remove(QStringLiteral(".git"));
        if (!name.isEmpty())
            path->setText(Settings::str(QStringLiteral("env/projectsLocation")) + u'/' + name);
    });
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    QProcess git;
    connect(buttons, &QDialogButtonBox::accepted, &dlg, [&] {
        if (url->text().trimmed().isEmpty())
            return;
        QDir().mkpath(QFileInfo(path->text()).absolutePath());
        progress->show();
        clone->setEnabled(false);
        status->setText(tr("Cloning %1...").arg(url->text()));
        git.setProcessChannelMode(QProcess::MergedChannels);
        git.start(QStringLiteral("git"), {QStringLiteral("clone"), QStringLiteral("--progress"), url->text().trimmed(), path->text()});
    });
    connect(&git, &QProcess::readyRead, &dlg, [&] {
        const QString out = QString::fromLocal8Bit(git.readAll()).trimmed();
        if (!out.isEmpty())
            status->setText(out.section(u'\r', -1).section(u'\n', -1));
    });
    connect(&git, &QProcess::finished, &dlg, [&](int code) {
        progress->hide();
        clone->setEnabled(true);
        if (code == 0)
            dlg.accept();
        else
            status->setText(tr("git clone failed (exit code %1).").arg(code));
    });
    if (dlg.exec() != QDialog::Accepted)
        return {};
    // Prefer a solution file inside the clone, otherwise open the folder.
    QDirIterator it(path->text(), {QStringLiteral("*.nsln")}, QDir::Files, QDirIterator::Subdirectories);
    return it.hasNext() ? it.next() : path->text();
}

void StartWindow::doClone()
{
    const QString p = runCloneDialog(this);
    if (p.isEmpty())
        return;
    m_path = p;
    m_choice = p.endsWith(QStringLiteral(".nsln")) ? Choice::OpenSolution : Choice::OpenFolder;
    accept();
}
