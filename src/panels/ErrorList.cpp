#include "ErrorList.h"
#include "ToolWindowHeader.h"

#include "core/IconProvider.h"

#include <QComboBox>
#include <QFileInfo>
#include <QHeaderView>
#include <QLineEdit>
#include <QTableView>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>

// ------------------------------------------------------------------ model

int DiagnosticModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_items.size());
}

int DiagnosticModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColCount;
}

QVariant DiagnosticModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_items.size())
        return {};
    const Diagnostic &d = m_items.at(index.row());
    if (role == Qt::DecorationRole && index.column() == ColSeverity) {
        switch (d.severity) {
        case Diagnostic::Severity::Error: return IconProvider::icon(QStringLiteral("error"));
        case Diagnostic::Severity::Warning: return IconProvider::icon(QStringLiteral("warning"));
        case Diagnostic::Severity::Note: return IconProvider::icon(QStringLiteral("info"));
        }
    }
    if (role == Qt::DisplayRole) {
        switch (index.column()) {
        case ColCode: return d.code;
        case ColDescription: return d.message;
        case ColProject: return d.project;
        case ColFile: return d.file.isEmpty() ? QString() : QFileInfo(d.file).fileName();
        case ColLine: return d.line > 0 ? QVariant(d.line) : QVariant();
        default: return {};
        }
    }
    if (role == Qt::ToolTipRole) {
        if (index.column() == ColFile)
            return d.file;
        if (index.column() == ColDescription)
            return d.message;
    }
    if (role == Qt::UserRole) // sort key for severity
        return int(d.severity);
    return {};
}

QVariant DiagnosticModel::headerData(int section, Qt::Orientation o, int role) const
{
    if (o != Qt::Horizontal || role != Qt::DisplayRole)
        return {};
    switch (section) {
    case ColSeverity: return QString();
    case ColCode: return tr("Code");
    case ColDescription: return tr("Description");
    case ColProject: return tr("Project");
    case ColFile: return tr("File");
    case ColLine: return tr("Line");
    default: return {};
    }
}

void DiagnosticModel::setDiagnostics(const QVector<Diagnostic> &d)
{
    beginResetModel();
    m_items = d;
    endResetModel();
}

bool DiagnosticFilter::filterAcceptsRow(int row, const QModelIndex &) const
{
    const auto *m = static_cast<DiagnosticModel *>(sourceModel());
    const Diagnostic &d = m->at(row);
    if (d.severity == Diagnostic::Severity::Error && !showErrors)
        return false;
    if (d.severity == Diagnostic::Severity::Warning && !showWarnings)
        return false;
    if (d.severity == Diagnostic::Severity::Note && !showMessages)
        return false;
    if (!scopeFile.isEmpty() && d.file != scopeFile)
        return false;
    if (!text.isEmpty() && !d.message.contains(text, Qt::CaseInsensitive) && !d.code.contains(text, Qt::CaseInsensitive)
        && !d.file.contains(text, Qt::CaseInsensitive))
        return false;
    return true;
}

// ------------------------------------------------------------------ widget

ErrorList::ErrorList(QWidget *parent)
    : QWidget(parent)
    , m_model(new DiagnosticModel(this))
    , m_filter(new DiagnosticFilter(this))
{
    m_filter->setSourceModel(m_model);
    m_filter->setSortRole(Qt::DisplayRole);

    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);
    QToolBar *tb = ToolWindowHeader::makePaneToolbar(this);
    m_scope = new QComboBox(tb);
    m_scope->addItems({tr("Entire Solution"), tr("Current Document")});
    tb->addWidget(m_scope);
    tb->addSeparator();
    auto mkToggle = [&](const QString &icon) {
        auto *b = new QToolButton(tb);
        IconProvider::bind(b, icon);
        b->setCheckable(true);
        b->setChecked(true);
        b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        tb->addWidget(b);
        return b;
    };
    m_errBtn = mkToggle(QStringLiteral("error"));
    m_warnBtn = mkToggle(QStringLiteral("warning"));
    m_msgBtn = mkToggle(QStringLiteral("info"));
    tb->addSeparator();
    m_source = new QComboBox(tb);
    m_source->addItems({tr("Build + IntelliSense"), tr("Build Only"), tr("IntelliSense Only")});
    tb->addWidget(m_source);
    auto *spacer = new QWidget(tb);
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    tb->addWidget(spacer);
    m_search = new QLineEdit(tb);
    m_search->setPlaceholderText(tr("Search Error List"));
    m_search->setClearButtonEnabled(true);
    m_search->setFixedWidth(220);
    tb->addWidget(m_search);
    v->addWidget(tb);

    m_view = new QTableView(this);
    m_view->setModel(m_filter);
    m_view->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_view->setSelectionMode(QAbstractItemView::SingleSelection);
    m_view->setShowGrid(false);
    m_view->setSortingEnabled(true);
    m_view->setWordWrap(false);
    m_view->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_view->verticalHeader()->hide();
    m_view->verticalHeader()->setDefaultSectionSize(22);
    m_view->horizontalHeader()->setHighlightSections(false);
    m_view->horizontalHeader()->setSectionResizeMode(DiagnosticModel::ColDescription, QHeaderView::Stretch);
    m_view->setColumnWidth(DiagnosticModel::ColSeverity, 28);
    m_view->setColumnWidth(DiagnosticModel::ColCode, 140);
    m_view->setColumnWidth(DiagnosticModel::ColProject, 120);
    m_view->setColumnWidth(DiagnosticModel::ColFile, 140);
    m_view->setColumnWidth(DiagnosticModel::ColLine, 50);
    m_view->sortByColumn(-1, Qt::AscendingOrder);
    v->addWidget(m_view, 1);

    connect(m_view, &QTableView::activated, this, [this](const QModelIndex &idx) {
        const Diagnostic &d = m_model->at(m_filter->mapToSource(idx).row());
        if (!d.file.isEmpty())
            emit navigateRequested(d.file, d.line, d.column);
    });
    connect(m_view, &QTableView::doubleClicked, m_view, &QTableView::activated);
    auto refilter = [this] {
        m_filter->showErrors = m_errBtn->isChecked();
        m_filter->showWarnings = m_warnBtn->isChecked();
        m_filter->showMessages = m_msgBtn->isChecked();
        m_filter->scopeFile = m_scope->currentIndex() == 1 ? m_currentFile : QString();
        m_filter->text = m_search->text();
        m_filter->refresh();
    };
    for (QToolButton *b : {m_errBtn, m_warnBtn, m_msgBtn})
        connect(b, &QToolButton::toggled, this, refilter);
    connect(m_scope, &QComboBox::currentIndexChanged, this, refilter);
    connect(m_search, &QLineEdit::textChanged, this, refilter);
    connect(m_source, &QComboBox::currentIndexChanged, this, &ErrorList::rebuildModel);
    updateCounts();
}

void ErrorList::clearBuild()
{
    m_build.clear();
    rebuildModel();
}

void ErrorList::addBuild(const Diagnostic &d)
{
    if (m_build.contains(d))
        return;
    m_build.append(d);
    // Coalesce bursts of diagnostics into one model reset.
    if (!m_rebuildQueued) {
        m_rebuildQueued = true;
        QTimer::singleShot(60, this, [this] {
            m_rebuildQueued = false;
            rebuildModel();
        });
    }
}

void ErrorList::setLive(const QString &file, const QVector<Diagnostic> &diags)
{
    if (diags.isEmpty())
        m_live.remove(file);
    else
        m_live.insert(file, diags);
    rebuildModel();
}

void ErrorList::setCurrentFile(const QString &file)
{
    m_currentFile = file;
    if (m_scope->currentIndex() == 1) {
        m_filter->scopeFile = file;
        m_filter->refresh();
    }
}

QVector<Diagnostic> ErrorList::buildDiagnosticsFor(const QString &file) const
{
    QVector<Diagnostic> out;
    for (const Diagnostic &d : m_build)
        if (d.file == file)
            out.append(d);
    return out;
}

int ErrorList::errorCount() const
{
    int n = 0;
    for (const Diagnostic &d : m_build)
        n += d.severity == Diagnostic::Severity::Error;
    return n;
}

void ErrorList::rebuildModel()
{
    QVector<Diagnostic> all;
    const int src = m_source->currentIndex();
    if (src != 2)
        all += m_build;
    if (src != 1) {
        for (auto it = m_live.cbegin(); it != m_live.cend(); ++it)
            for (const Diagnostic &d : it.value())
                if (!all.contains(d))
                    all.append(d);
    }
    m_model->setDiagnostics(all);
    updateCounts();
}

void ErrorList::updateCounts()
{
    int e = 0, w = 0, m = 0;
    for (int i = 0; i < m_model->rowCount(); ++i) {
        switch (m_model->at(i).severity) {
        case Diagnostic::Severity::Error: ++e; break;
        case Diagnostic::Severity::Warning: ++w; break;
        case Diagnostic::Severity::Note: ++m; break;
        }
    }
    m_errBtn->setText(tr("%n Error(s)", nullptr, e));
    m_warnBtn->setText(tr("%n Warning(s)", nullptr, w));
    m_msgBtn->setText(tr("%n Message(s)", nullptr, m));
    emit countsChanged(e, w);
}
