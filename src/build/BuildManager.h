#pragma once

#include "Diagnostic.h"

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QVector>
#include <memory>

class Project;
class Solution;
class QProcess;

// Incremental, parallel GCC build engine.
//  * one compiler process per translation unit, up to N at once
//  * dependency tracking through -MMD .d files (headers trigger rebuilds)
//  * a flags fingerprint per project forces a rebuild when options change
//  * VS-style "1>" prefixed output and a build summary
class BuildManager : public QObject
{
    Q_OBJECT
public:
    enum class Action { Build, Rebuild, Clean };

    struct Request
    {
        Solution *solution = nullptr;
        QVector<Project *> projects; // empty = whole solution
        std::shared_ptr<Project> looseProject; // single-file build without a solution
        QString configuration = QStringLiteral("Debug");
        QString platform = QStringLiteral("x64");
        Action action = Action::Build;
    };

    struct Summary
    {
        int succeeded = 0, failed = 0, upToDate = 0, skipped = 0;
        int errors = 0, warnings = 0;
        qint64 elapsedMs = 0;
        bool cancelled = false;
        bool ok() const { return failed == 0 && !cancelled; }
    };

    explicit BuildManager(QObject *parent = nullptr);
    ~BuildManager() override;

    bool isBusy() const { return m_busy; }
    void start(const Request &request);
    void cancel();

    // Shared with the live analyzer so squiggles match real builds.
    static QStringList compileFlags(const Project &p, const QString &configuration, const QString &platform,
                                    const QString &solutionDir, bool cLanguage);
    static QString compilerFor(const Project &p, const QString &file);
    static int jobCount();
    // A temporary project wrapping a single source file.
    static std::shared_ptr<Project> makeLooseProject(const QString &file);

signals:
    void started(const QString &title);
    void output(const QString &line);
    void diagnostic(const Diagnostic &d);
    void progress(int done, int total);
    void finished(const BuildManager::Summary &summary);

private:
    struct Job
    {
        QString source, object, depFile, program;
        QStringList args;
    };
    struct ProjectState
    {
        Project *project = nullptr;
        int index = 0;
        QVector<Job> pending;
        int running = 0;
        int compiled = 0;
        bool failed = false;
        QStringList objects;
        QString target;
    };

    void startNextProject();
    void beginProject(Project *p);
    void scheduleJobs();
    void onJobFinished(QProcess *proc, const Job &job, int exitCode);
    void linkProject();
    void finishProject(bool ok, bool upToDate = false);
    void finishAll();
    bool needsCompile(const Job &job);
    qint64 mtime(const QString &path);
    void emitLines(const QByteArray &data, const QString &workDir);
    void line(const QString &text);

    Request m_req;
    QVector<Project *> m_order;
    int m_orderPos = 0;
    ProjectState m_state;
    QHash<QString, qint64> m_mtimeCache;
    QHash<QString, bool> m_projectOk; // name -> success
    QVector<QPointer<QProcess>> m_procs;
    QElapsedTimer m_timer;
    Summary m_summary;
    bool m_busy = false;
    bool m_cancel = false;
    int m_totalJobs = 0, m_doneJobs = 0;
    QString m_solutionDir;
};

Q_DECLARE_METATYPE(BuildManager::Summary)
