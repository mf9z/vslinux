#pragma once

#include "build/Diagnostic.h"

#include <QAbstractTableModel>
#include <QHash>
#include <QSortFilterProxyModel>
#include <QWidget>

class QComboBox;
class QLineEdit;
class QTableView;
class QToolButton;

class DiagnosticModel : public QAbstractTableModel
{
    Q_OBJECT
public:
    enum Column { ColSeverity, ColCode, ColDescription, ColProject, ColFile, ColLine, ColCount };
    using QAbstractTableModel::QAbstractTableModel;

    int rowCount(const QModelIndex &parent = {}) const override;
    int columnCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation o, int role) const override;

    void setDiagnostics(const QVector<Diagnostic> &d);
    const Diagnostic &at(int row) const { return m_items.at(row); }

private:
    QVector<Diagnostic> m_items;
};

class DiagnosticFilter : public QSortFilterProxyModel
{
    Q_OBJECT
public:
    using QSortFilterProxyModel::QSortFilterProxyModel;
    bool showErrors = true, showWarnings = true, showMessages = true;
    QString scopeFile; // empty = all
    QString text;
    void refresh()
    {
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
        beginFilterChange();
        endFilterChange();
#else
        invalidateRowsFilter(); // deprecated in 6.13, but all there is before 6.9
#endif
    }

protected:
    bool filterAcceptsRow(int row, const QModelIndex &parent) const override;
};

// Error List tool window: build + live ("IntelliSense") diagnostics.
class ErrorList : public QWidget
{
    Q_OBJECT
public:
    explicit ErrorList(QWidget *parent = nullptr);

    void clearBuild();
    void addBuild(const Diagnostic &d);
    void setLive(const QString &file, const QVector<Diagnostic> &diags);
    void setCurrentFile(const QString &file);
    QVector<Diagnostic> buildDiagnosticsFor(const QString &file) const;
    int errorCount() const;

signals:
    void navigateRequested(const QString &file, int line, int column);
    void countsChanged(int errors, int warnings);

private:
    void rebuildModel();
    void updateCounts();

    DiagnosticModel *m_model;
    DiagnosticFilter *m_filter;
    QTableView *m_view;
    QComboBox *m_scope;
    QComboBox *m_source;
    QToolButton *m_errBtn, *m_warnBtn, *m_msgBtn;
    QLineEdit *m_search;
    QVector<Diagnostic> m_build;
    QHash<QString, QVector<Diagnostic>> m_live;
    QString m_currentFile;
    bool m_rebuildQueued = false;
};
