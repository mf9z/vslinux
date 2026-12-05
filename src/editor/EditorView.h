#pragma once

#include "build/Diagnostic.h"

#include <QDateTime>
#include <QTimer>
#include <QWidget>
#include <functional>

class CodeEditor;
class FindBar;
class QComboBox;
class QLabel;
class QToolButton;
class QFileSystemWatcher;

// One open document: navigation bar + editor + find overlay + footer.
class EditorView : public QWidget
{
    Q_OBJECT
public:
    explicit EditorView(QWidget *parent = nullptr);
    ~EditorView() override;

    bool load(const QString &path, QString *error = nullptr);
    bool save(QString *error = nullptr);
    bool saveAs(const QString &path, QString *error = nullptr);
    void reload();

    QString filePath() const { return m_path; }
    QString displayName() const;
    bool isModified() const;
    bool isUntitled() const { return m_path.isEmpty(); }
    void setUntitledName(const QString &n) { m_untitledName = n; }
    void setProjectName(const QString &name);
    CodeEditor *editor() const { return m_editor; }
    FindBar *findBar() const { return m_findBar; }

    void setBuildDiagnostics(const QVector<Diagnostic> &d);
    QVector<Diagnostic> liveDiagnostics() const { return m_live; }
    void requestAnalysis();

    // Supplies compiler flags for live analysis: file -> {compiler, flags...}.
    static std::function<QStringList(const QString &file)> flagsProvider;

signals:
    void modificationChanged(bool modified);
    void cursorInfoChanged(int line, int col, int ch);
    void liveDiagnosticsChanged(const QVector<Diagnostic> &diags);
    void showErrorListRequested();
    void saved(const QString &path);

protected:
    void resizeEvent(QResizeEvent *e) override;
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    void updateNavigation();
    void updateFooterIssues();
    void onExternalChange(const QString &path);
    void refreshDiagnosticsInEditor();

    CodeEditor *m_editor;
    FindBar *m_findBar;
    QWidget *m_navBar;
    QComboBox *m_navProject, *m_navScope, *m_navMember;
    QComboBox *m_zoom;
    QToolButton *m_issues;
    QLabel *m_lnLabel, *m_chLabel, *m_indentLabel, *m_eolLabel, *m_encLabel;
    QString m_path;
    QString m_untitledName = QStringLiteral("Untitled");
    bool m_crlf = false;
    QFileSystemWatcher *m_watcher = nullptr;
    QDateTime m_savedStamp;
    bool m_ignoreNextChange = false;
    QTimer m_navTimer;
    QTimer m_analysisTimer;
    QVector<Diagnostic> m_live;
    QVector<Diagnostic> m_build;
    struct NavEntry
    {
        QString name;
        int line;
        bool isScope;
    };
    QVector<NavEntry> m_navEntries;
    bool m_updatingNav = false;
};
