#include "BuildManager.h"
#include "DiagnosticParser.h"

#include "core/Settings.h"
#include "project/Solution.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QThread>

namespace {

QStringList splitFlags(const QString &s)
{
    return s.trimmed().isEmpty() ? QStringList() : QProcess::splitCommand(s);
}

// Parses a make-style dependency file written by -MMD.
QStringList parseDepFile(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    const QByteArray data = f.readAll();
    QStringList deps;
    QString cur;
    bool afterColon = false;
    for (qsizetype i = 0; i < data.size(); ++i) {
        const char c = data.at(i);
        if (c == '\\' && i + 1 < data.size()) {
            const char n = data.at(i + 1);
            if (n == '\n') { ++i; continue; }
            if (n == ' ') { cur += u' '; ++i; continue; }
        }
        if (c == ':' && !afterColon && (i + 1 >= data.size() || data.at(i + 1) == ' ' || data.at(i + 1) == '\n')) {
            afterColon = true;
            cur.clear();
            continue;
        }
        if (c == ' ' || c == '\n' || c == '\t' || c == '\r') {
            if (afterColon && !cur.isEmpty())
                deps << cur;
            cur.clear();
            if (c == '\n')
                break; // first rule is the object; -MP phony rules follow
            continue;
        }
        cur += QLatin1Char(c);
    }
    if (afterColon && !cur.isEmpty())
        deps << cur;
    return deps;
}

QString timeString()
{
    return QLocale().toString(QTime::currentTime(), QLocale::ShortFormat);
}

} // namespace

BuildManager::BuildManager(QObject *parent)
    : QObject(parent)
{
    qRegisterMetaType<Diagnostic>();
    qRegisterMetaType<BuildManager::Summary>();
}

BuildManager::~BuildManager()
{
    for (auto &p : m_procs)
        if (p) {
            p->disconnect();
            p->kill();
            p->waitForFinished(500);
        }
}

int BuildManager::jobCount()
{
    const int configured = Settings::integer(QStringLiteral("build/jobs"));
    return configured > 0 ? configured : qMax(1, QThread::idealThreadCount());
}

QString BuildManager::compilerFor(const Project &p, const QString &file)
{
    const bool c = QFileInfo(file).suffix() == u"c";
    return Settings::str(c ? QStringLiteral("build/cc") : QStringLiteral("build/cxx"));
}

QStringList BuildManager::compileFlags(const Project &p, const QString &config, const QString &platform,
                                       const QString &solutionDir, bool cLanguage)
{
    const BuildConfiguration cfg = p.configuration(config);
    QStringList a;
    a << (cLanguage ? QStringLiteral("-std=") + p.cStandard : QStringLiteral("-std=") + p.cxxStandard);
    if (!cfg.optimization.isEmpty())
        a << cfg.optimization;
    if (cfg.debugInfo)
        a << QStringLiteral("-g");
    if (p.warningLevel == u"all")
        a << QStringLiteral("-Wall");
    else if (p.warningLevel == u"extra")
        a << QStringLiteral("-Wall") << QStringLiteral("-Wextra");
    else if (p.warningLevel == u"pedantic")
        a << QStringLiteral("-Wall") << QStringLiteral("-Wextra") << QStringLiteral("-Wpedantic");
    else if (p.warningLevel == u"none")
        a << QStringLiteral("-w");
    if (p.warningsAsErrors)
        a << QStringLiteral("-Werror");
    for (const QString &d : p.defines)
        a << QStringLiteral("-D") + d;
    for (const QString &d : cfg.defines)
        a << QStringLiteral("-D") + d;
    for (const QString &inc : p.includeDirs)
        a << QStringLiteral("-I") + p.absolutePath(p.expand(inc, solutionDir, config, platform));
    if (p.type == Project::Type::SharedLibrary)
        a << QStringLiteral("-fPIC");
    if (platform == u"x86")
        a << QStringLiteral("-m32");
    if (cfg.sanitizers)
        a << QStringLiteral("-fsanitize=address,undefined") << QStringLiteral("-fno-omit-frame-pointer");
    a << splitFlags(cfg.extraCompilerFlags);
    a << splitFlags(Settings::str(QStringLiteral("build/extraFlags")));
    return a;
}

std::shared_ptr<Project> BuildManager::makeLooseProject(const QString &file)
{
    auto p = std::make_shared<Project>();
    const QFileInfo fi(file);
    p->name = fi.completeBaseName();
    p->filePath = fi.absolutePath() + u'/' + p->name + QStringLiteral(".nproj");
    p->files.append({fi.fileName(), Project::filterForFile(file)});
    p->language = fi.suffix() == u"c" ? Project::Language::C : Project::Language::Cpp;
    const QString hash = QString::fromLatin1(
        QCryptographicHash::hash(fi.absoluteFilePath().toUtf8(), QCryptographicHash::Md5).toHex().left(12));
    const QString cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/loose/") + hash;
    p->outputDir = QStringLiteral("$(ProjectDir)");
    p->intermediateDir = cache + QStringLiteral("/$(Configuration)");
    p->ensureDefaultConfigurations();
    return p;
}

void BuildManager::start(const Request &request)
{
    if (m_busy)
        return;
    m_req = request;
    m_busy = true;
    m_cancel = false;
    m_summary = {};
    m_mtimeCache.clear();
    m_projectOk.clear();
    m_totalJobs = m_doneJobs = 0;
    m_timer.start();

    if (m_req.looseProject) {
        m_order = {m_req.looseProject.get()};
        m_solutionDir = m_req.looseProject->directory();
    } else if (m_req.solution) {
        m_order = m_req.solution->buildOrder(m_req.projects);
        m_solutionDir = m_req.solution->directory();
    } else {
        m_order.clear();
    }
    m_orderPos = 0;

    const QString verb = m_req.action == Action::Clean ? tr("Clean") : m_req.action == Action::Rebuild ? tr("Rebuild All") : tr("Build");
    emit started(verb);
    line(tr("%1 started at %2...").arg(verb, timeString()));
    startNextProject();
}

void BuildManager::cancel()
{
    if (!m_busy)
        return;
    m_cancel = true;
    m_summary.cancelled = true;
    for (auto &p : m_procs)
        if (p)
            p->kill();
}

void BuildManager::line(const QString &text)
{
    emit output(text);
}

qint64 BuildManager::mtime(const QString &path)
{
    auto it = m_mtimeCache.constFind(path);
    if (it != m_mtimeCache.constEnd())
        return it.value();
    const QFileInfo fi(path);
    const qint64 t = fi.exists() ? fi.lastModified().toMSecsSinceEpoch() : -1;
    m_mtimeCache.insert(path, t);
    return t;
}

bool BuildManager::needsCompile(const Job &job)
{
    const qint64 obj = mtime(job.object);
    if (obj < 0 || mtime(job.source) > obj)
        return true;
    const QStringList deps = parseDepFile(job.depFile);
    if (deps.isEmpty())
        return true;
    for (const QString &d : deps) {
        const qint64 t = mtime(QDir::isAbsolutePath(d) ? d : QFileInfo(job.source).absolutePath() + u'/' + d);
        if (t < 0 || t > obj)
            return true;
    }
    return false;
}

void BuildManager::startNextProject()
{
    if (m_cancel || m_orderPos >= m_order.size()) {
        finishAll();
        return;
    }
    beginProject(m_order.at(m_orderPos++));
}

void BuildManager::beginProject(Project *p)
{
    m_state = {};
    m_state.project = p;
    m_state.index = m_orderPos;
    const QString cfg = m_req.configuration, plat = m_req.platform;
    const QString prefix = QString::number(m_state.index) + u'>';
    const QString intDir = p->expand(p->intermediateDir, m_solutionDir, cfg, plat);
    m_state.target = p->targetPath(m_solutionDir, cfg, plat);

    if (m_req.action == Action::Clean || m_req.action == Action::Rebuild) {
        const QString what = m_req.action == Action::Clean ? tr("Clean") : tr("Rebuild All");
        line(prefix + tr("------ %1 started: Project: %2, Configuration: %3 %4 ------").arg(what, p->name, cfg, plat));
        QDir(intDir).removeRecursively();
        QFile::remove(m_state.target);
        m_mtimeCache.clear();
        if (m_req.action == Action::Clean) {
            line(prefix + tr("Deleted intermediate files in %1").arg(intDir));
            finishProject(true);
            return;
        }
    } else {
        line(prefix + tr("------ Build started: Project: %1, Configuration: %2 %3 ------").arg(p->name, cfg, plat));
    }

    // Skip if a dependency failed.
    for (const QString &dep : p->dependencies) {
        if (m_projectOk.contains(dep) && !m_projectOk.value(dep)) {
            line(prefix + tr("Skipped: dependency '%1' failed to build.").arg(dep));
            m_summary.skipped++;
            m_projectOk.insert(p->name, false);
            startNextProject();
            return;
        }
    }

    const QStringList sources = p->sourceFiles();
    if (sources.isEmpty()) {
        line(prefix + tr("warning: project '%1' has no source files.").arg(p->name));
    }
    QDir().mkpath(intDir);

    // Flags fingerprint: any option change triggers a full recompile.
    const QStringList cxxFlags = compileFlags(*p, cfg, plat, m_solutionDir, false);
    const QStringList cFlags = compileFlags(*p, cfg, plat, m_solutionDir, true);
    const QByteArray fingerprint = QCryptographicHash::hash(
        (cxxFlags.join(u'\x1f') + u'\x1e' + cFlags.join(u'\x1f') + Settings::str(QStringLiteral("build/cxx"))
         + Settings::str(QStringLiteral("build/cc"))).toUtf8(), QCryptographicHash::Sha1).toHex();
    const QString fpPath = intDir + QStringLiteral("/.nova-flags");
    bool flagsChanged = true;
    {
        QFile fp(fpPath);
        if (fp.open(QIODevice::ReadOnly))
            flagsChanged = fp.readAll() != fingerprint;
    }
    if (flagsChanged) {
        QFile fp(fpPath);
        if (fp.open(QIODevice::WriteOnly | QIODevice::Truncate))
            fp.write(fingerprint);
    }

    const bool quiet = Settings::integer(QStringLiteral("build/verbosity")) < 2;
    for (const QString &src : sources) {
        const QString rel = p->relativePath(src).replace(QStringLiteral("../"), QStringLiteral("__/"));
        Job j;
        j.source = src;
        j.object = intDir + u'/' + rel + QStringLiteral(".o");
        j.depFile = intDir + u'/' + rel + QStringLiteral(".d");
        j.program = compilerFor(*p, src);
        const bool isC = QFileInfo(src).suffix() == u"c";
        j.args << (isC ? cFlags : cxxFlags);
        j.args << QStringLiteral("-fdiagnostics-color=never");
        if (quiet)
            j.args << QStringLiteral("-fno-diagnostics-show-caret");
        j.args << QStringLiteral("-MMD") << QStringLiteral("-MP") << QStringLiteral("-MF") << j.depFile
               << QStringLiteral("-c") << src << QStringLiteral("-o") << j.object;
        m_state.objects << j.object;
        if (flagsChanged || m_req.action == Action::Rebuild || needsCompile(j)) {
            QDir().mkpath(QFileInfo(j.object).absolutePath());
            m_state.pending.append(j);
        }
    }
    m_totalJobs += m_state.pending.size();
    emit progress(m_doneJobs, m_totalJobs);
    if (m_state.pending.isEmpty()) {
        linkProject();
        return;
    }
    scheduleJobs();
}

void BuildManager::scheduleJobs()
{
    const int maxJobs = jobCount();
    const QString prefix = QString::number(m_state.index) + u'>';
    while (!m_cancel && !m_state.pending.isEmpty() && m_state.running < maxJobs) {
        const Job job = m_state.pending.takeFirst();
        auto *proc = new QProcess(this);
        proc->setProcessChannelMode(QProcess::MergedChannels);
        proc->setWorkingDirectory(m_state.project->directory());
        m_procs.append(proc);
        m_state.running++;
        line(prefix + QFileInfo(job.source).fileName());
        if (Settings::integer(QStringLiteral("build/verbosity")) >= 2)
            line(prefix + job.program + u' ' + job.args.join(u' '));
        connect(proc, &QProcess::finished, this, [this, proc, job](int code, QProcess::ExitStatus st) {
            onJobFinished(proc, job, st == QProcess::NormalExit ? code : -1);
        });
        connect(proc, &QProcess::errorOccurred, this, [this, proc, job](QProcess::ProcessError e) {
            if (e == QProcess::FailedToStart) {
                line(QString::number(m_state.index) + u'>' + tr("error: could not start compiler '%1'. Check Tools > Options > Build > GCC.").arg(job.program));
                onJobFinished(proc, job, -1);
            }
        });
        proc->start(job.program, job.args);
    }
}

void BuildManager::emitLines(const QByteArray &data, const QString &workDir)
{
    const QString prefix = QString::number(m_state.index) + u'>';
    const auto lines = QString::fromUtf8(data).split(u'\n');
    for (const QString &raw : lines) {
        if (raw.isEmpty())
            continue;
        const QString l = DiagnosticParser::stripAnsi(raw);
        line(prefix + l);
        if (auto d = DiagnosticParser::parseLine(l, workDir)) {
            if (d->severity == Diagnostic::Severity::Note)
                continue;
            d->project = m_state.project->name;
            if (d->severity == Diagnostic::Severity::Error)
                m_summary.errors++;
            else
                m_summary.warnings++;
            emit diagnostic(*d);
        }
    }
}

void BuildManager::onJobFinished(QProcess *proc, const Job &job, int exitCode)
{
    if (!m_procs.contains(proc))
        return; // already handled (errorOccurred + finished)
    m_procs.removeAll(proc);
    emitLines(proc->readAll(), m_state.project->directory());
    proc->deleteLater();
    m_state.running--;
    m_doneJobs++;
    emit progress(m_doneJobs, m_totalJobs);
    if (exitCode != 0) {
        m_state.failed = true;
        QFile::remove(job.object);
    } else {
        m_state.compiled++;
    }
    if (m_cancel) {
        if (m_state.running == 0)
            finishProject(false);
        return;
    }
    if (!m_state.pending.isEmpty()) {
        scheduleJobs();
        return;
    }
    if (m_state.running > 0)
        return;
    if (m_state.failed)
        finishProject(false);
    else
        linkProject();
}

void BuildManager::linkProject()
{
    Project *p = m_state.project;
    const QString prefix = QString::number(m_state.index) + u'>';
    const QString cfg = m_req.configuration, plat = m_req.platform;
    const BuildConfiguration bc = p->configuration(cfg);

    // Libraries produced by dependency projects.
    QStringList depLibs;
    qint64 newestInput = 0;
    for (const QString &depName : p->dependencies) {
        Project *dep = m_req.solution ? m_req.solution->project(depName) : nullptr;
        if (dep && dep->type != Project::Type::Application) {
            const QString lib = dep->targetPath(m_solutionDir, cfg, plat);
            depLibs << lib;
            newestInput = qMax(newestInput, mtime(lib));
        }
    }
    for (const QString &o : m_state.objects)
        newestInput = qMax(newestInput, mtime(o));

    m_mtimeCache.remove(m_state.target);
    const qint64 targetTime = mtime(m_state.target);
    if (m_state.compiled == 0 && targetTime >= 0 && targetTime >= newestInput && m_req.action != Action::Rebuild) {
        line(prefix + tr("%1 is up to date.").arg(p->name));
        finishProject(true, true);
        return;
    }
    if (m_state.objects.isEmpty()) {
        finishProject(true);
        return;
    }
    QDir().mkpath(QFileInfo(m_state.target).absolutePath());

    QString program;
    QStringList args;
    if (p->type == Project::Type::StaticLibrary) {
        QFile::remove(m_state.target);
        program = Settings::str(QStringLiteral("build/ar"));
        args << QStringLiteral("rcs") << m_state.target << m_state.objects;
    } else {
        bool anyCpp = p->language == Project::Language::Cpp;
        for (const QString &o : m_state.objects)
            if (!o.endsWith(QStringLiteral(".c.o")))
                anyCpp = true;
        program = Settings::str(anyCpp ? QStringLiteral("build/cxx") : QStringLiteral("build/cc"));
        if (p->type == Project::Type::SharedLibrary)
            args << QStringLiteral("-shared");
        args << m_state.objects << QStringLiteral("-o") << m_state.target;
        if (plat == u"x86")
            args << QStringLiteral("-m32");
        if (bc.sanitizers)
            args << QStringLiteral("-fsanitize=address,undefined");
        args << depLibs;
        for (const QString &d : p->libraryDirs)
            args << QStringLiteral("-L") + p->absolutePath(p->expand(d, m_solutionDir, cfg, plat));
        for (const QString &l : p->libraries)
            args << (l.startsWith(u'-') ? l : QStringLiteral("-l") + l);
        args << splitFlags(bc.extraLinkerFlags);
        args << QStringLiteral("-fdiagnostics-color=never");
    }
    if (Settings::integer(QStringLiteral("build/verbosity")) >= 2)
        line(prefix + program + u' ' + args.join(u' '));

    auto *proc = new QProcess(this);
    proc->setProcessChannelMode(QProcess::MergedChannels);
    proc->setWorkingDirectory(p->directory());
    m_procs.append(proc);
    connect(proc, &QProcess::finished, this, [this, proc](int code, QProcess::ExitStatus st) {
        if (!m_procs.contains(proc))
            return;
        m_procs.removeAll(proc);
        emitLines(proc->readAll(), m_state.project->directory());
        proc->deleteLater();
        const bool ok = st == QProcess::NormalExit && code == 0 && !m_cancel;
        if (ok)
            line(QString::number(m_state.index) + u'>' + m_state.project->name + QStringLiteral(".nproj -> ") + m_state.target);
        finishProject(ok);
    });
    connect(proc, &QProcess::errorOccurred, this, [this, proc, program](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart || !m_procs.contains(proc))
            return;
        m_procs.removeAll(proc);
        proc->deleteLater();
        line(QString::number(m_state.index) + u'>' + tr("error: could not start '%1'.").arg(program));
        finishProject(false);
    });
    proc->start(program, args);
}

void BuildManager::finishProject(bool ok, bool upToDate)
{
    if (m_state.project)
        m_projectOk.insert(m_state.project->name, ok);
    if (upToDate)
        m_summary.upToDate++;
    else if (ok)
        m_summary.succeeded++;
    else
        m_summary.failed++;
    if (!ok && !m_cancel && m_state.project)
        line(QString::number(m_state.index) + u'>' + tr("Done building project \"%1\" -- FAILED.").arg(m_state.project->name));
    startNextProject();
}

void BuildManager::finishAll()
{
    m_summary.elapsedMs = m_timer.elapsed();
    const bool clean = m_req.action == Action::Clean;
    const QString kind = clean ? tr("Clean") : m_req.action == Action::Rebuild ? tr("Rebuild All") : tr("Build");
    if (m_summary.cancelled)
        line(tr("========== %1: cancelled ==========").arg(kind));
    else if (clean)
        line(tr("========== Clean: %1 succeeded, %2 failed, %3 skipped ==========")
                 .arg(m_summary.succeeded).arg(m_summary.failed).arg(m_summary.skipped));
    else
        line(tr("========== %1: %2 succeeded, %3 failed, %4 up-to-date, %5 skipped ==========")
                 .arg(kind).arg(m_summary.succeeded).arg(m_summary.failed).arg(m_summary.upToDate).arg(m_summary.skipped));
    const double secs = m_summary.elapsedMs / 1000.0;
    line(tr("========== %1 completed at %2 and took %3 seconds ==========")
             .arg(kind, timeString(), QString::number(secs, 'f', 3)));
    m_busy = false;
    m_req.looseProject.reset();
    emit finished(m_summary);
}
