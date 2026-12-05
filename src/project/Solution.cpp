#include "Solution.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <functional>

namespace {

QJsonArray toArray(const QStringList &l)
{
    QJsonArray a;
    for (const QString &s : l)
        a.append(s);
    return a;
}

QStringList toList(const QJsonValue &v)
{
    QStringList out;
    const QJsonArray a = v.toArray();
    out.reserve(a.size());
    for (const auto &e : a)
        out << e.toString();
    return out;
}

const QSet<QString> &sourceExts()
{
    static const QSet<QString> s = {QStringLiteral("c"), QStringLiteral("cpp"), QStringLiteral("cc"),
                                    QStringLiteral("cxx"), QStringLiteral("c++"), QStringLiteral("C")};
    return s;
}

const QSet<QString> &headerExts()
{
    static const QSet<QString> s = {QStringLiteral("h"), QStringLiteral("hpp"), QStringLiteral("hh"),
                                    QStringLiteral("hxx"), QStringLiteral("inl"), QStringLiteral("ipp")};
    return s;
}

} // namespace

// ---------------------------------------------------------------- Project

QString Project::directory() const
{
    return QFileInfo(filePath).absolutePath();
}

QString Project::absolutePath(const QString &rel) const
{
    if (QDir::isAbsolutePath(rel))
        return QDir::cleanPath(rel);
    return QDir::cleanPath(directory() + u'/' + rel);
}

QString Project::relativePath(const QString &abs) const
{
    return QDir(directory()).relativeFilePath(abs);
}

bool Project::containsFile(const QString &absPath) const
{
    const QString clean = QDir::cleanPath(absPath);
    for (const ProjectFile &f : files)
        if (absolutePath(f.path) == clean)
            return true;
    return false;
}

QStringList Project::sourceFiles() const
{
    QStringList out;
    for (const ProjectFile &f : files)
        if (isCompilable(f.path))
            out << absolutePath(f.path);
    return out;
}

QString Project::expand(const QString &s, const QString &solutionDir, const QString &config,
                        const QString &platform) const
{
    QString sd = solutionDir.endsWith(u'/') ? solutionDir : solutionDir + u'/';
    QString pd = directory() + u'/';
    QString r = s;
    r.replace(QStringLiteral("$(SolutionDir)"), sd);
    r.replace(QStringLiteral("$(ProjectDir)"), pd);
    r.replace(QStringLiteral("$(Configuration)"), config);
    r.replace(QStringLiteral("$(Platform)"), platform);
    r.replace(QStringLiteral("$(ProjectName)"), name);
    return QDir::cleanPath(r);
}

QString Project::targetPath(const QString &solutionDir, const QString &config, const QString &platform) const
{
    const QString dir = expand(outputDir, solutionDir, config, platform);
    const QString base = expand(targetName, solutionDir, config, platform);
    switch (type) {
    case Type::StaticLibrary:
        return dir + QStringLiteral("/lib") + base + QStringLiteral(".a");
    case Type::SharedLibrary:
        return dir + QStringLiteral("/lib") + base + QStringLiteral(".so");
    case Type::Application:
        break;
    }
    return dir + u'/' + base;
}

BuildConfiguration Project::configuration(const QString &n) const
{
    if (configurations.contains(n))
        return configurations.value(n);
    BuildConfiguration c;
    if (n.compare(u"Release", Qt::CaseInsensitive) == 0) {
        c.optimization = QStringLiteral("-O2");
        c.debugInfo = false;
        c.defines = {QStringLiteral("NDEBUG")};
    } else {
        c.defines = {QStringLiteral("_DEBUG")};
    }
    return c;
}

void Project::ensureDefaultConfigurations()
{
    for (const QString &n : {QStringLiteral("Debug"), QStringLiteral("Release")})
        if (!configurations.contains(n))
            configurations.insert(n, configuration(n));
}

QString Project::filterForFile(const QString &path)
{
    const QString ext = QFileInfo(path).suffix();
    if (sourceExts().contains(ext))
        return QStringLiteral("Source Files");
    if (headerExts().contains(ext.toLower()))
        return QStringLiteral("Header Files");
    return QStringLiteral("Resource Files");
}

bool Project::isCompilable(const QString &path)
{
    return sourceExts().contains(QFileInfo(path).suffix());
}

bool Project::isHeader(const QString &path)
{
    return headerExts().contains(QFileInfo(path).suffix().toLower());
}

QString Project::typeName(Type t)
{
    switch (t) {
    case Type::Application: return QStringLiteral("Application (.out)");
    case Type::StaticLibrary: return QStringLiteral("Static library (.a)");
    case Type::SharedLibrary: return QStringLiteral("Shared library (.so)");
    }
    return {};
}

bool Project::load(const QString &path, QString *error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = f.errorString();
        return false;
    }
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &pe);
    if (!doc.isObject()) {
        if (error)
            *error = pe.errorString();
        return false;
    }
    const QJsonObject o = doc.object();
    filePath = QFileInfo(path).absoluteFilePath();
    name = o.value(QStringLiteral("name")).toString(QFileInfo(path).completeBaseName());
    const QString t = o.value(QStringLiteral("type")).toString();
    type = t == u"staticlib" ? Type::StaticLibrary : t == u"sharedlib" ? Type::SharedLibrary : Type::Application;
    language = o.value(QStringLiteral("language")).toString() == u"c" ? Language::C : Language::Cpp;
    files.clear();
    for (const auto &v : o.value(QStringLiteral("files")).toArray()) {
        const QJsonObject fo = v.toObject();
        ProjectFile pf{fo.value(QStringLiteral("path")).toString(), fo.value(QStringLiteral("filter")).toString()};
        if (pf.filter.isEmpty())
            pf.filter = filterForFile(pf.path);
        files.append(pf);
    }
    includeDirs = toList(o.value(QStringLiteral("includeDirs")));
    defines = toList(o.value(QStringLiteral("defines")));
    libraries = toList(o.value(QStringLiteral("libraries")));
    libraryDirs = toList(o.value(QStringLiteral("libraryDirs")));
    dependencies = toList(o.value(QStringLiteral("dependencies")));
    cxxStandard = o.value(QStringLiteral("cxxStandard")).toString(cxxStandard);
    cStandard = o.value(QStringLiteral("cStandard")).toString(cStandard);
    warningLevel = o.value(QStringLiteral("warningLevel")).toString(warningLevel);
    warningsAsErrors = o.value(QStringLiteral("warningsAsErrors")).toBool();
    outputDir = o.value(QStringLiteral("outputDir")).toString(outputDir);
    intermediateDir = o.value(QStringLiteral("intermediateDir")).toString(intermediateDir);
    targetName = o.value(QStringLiteral("targetName")).toString(targetName);
    debugArguments = o.value(QStringLiteral("debugArguments")).toString();
    workingDirectory = o.value(QStringLiteral("workingDirectory")).toString(workingDirectory);
    configurations.clear();
    const QJsonObject cfgs = o.value(QStringLiteral("configurations")).toObject();
    for (auto it = cfgs.begin(); it != cfgs.end(); ++it) {
        const QJsonObject c = it.value().toObject();
        BuildConfiguration bc;
        bc.optimization = c.value(QStringLiteral("optimization")).toString(QStringLiteral("-O0"));
        bc.debugInfo = c.value(QStringLiteral("debugInfo")).toBool(true);
        bc.defines = toList(c.value(QStringLiteral("defines")));
        bc.extraCompilerFlags = c.value(QStringLiteral("extraCompilerFlags")).toString();
        bc.extraLinkerFlags = c.value(QStringLiteral("extraLinkerFlags")).toString();
        bc.sanitizers = c.value(QStringLiteral("sanitizers")).toBool();
        configurations.insert(it.key(), bc);
    }
    ensureDefaultConfigurations();
    return true;
}

bool Project::save(QString *error) const
{
    QJsonObject o;
    o.insert(QStringLiteral("name"), name);
    o.insert(QStringLiteral("type"), type == Type::StaticLibrary ? QStringLiteral("staticlib")
                                     : type == Type::SharedLibrary ? QStringLiteral("sharedlib")
                                                                   : QStringLiteral("application"));
    o.insert(QStringLiteral("language"), language == Language::C ? QStringLiteral("c") : QStringLiteral("c++"));
    QJsonArray fa;
    for (const ProjectFile &pf : files)
        fa.append(QJsonObject{{QStringLiteral("path"), pf.path}, {QStringLiteral("filter"), pf.filter}});
    o.insert(QStringLiteral("files"), fa);
    o.insert(QStringLiteral("includeDirs"), toArray(includeDirs));
    o.insert(QStringLiteral("defines"), toArray(defines));
    o.insert(QStringLiteral("libraries"), toArray(libraries));
    o.insert(QStringLiteral("libraryDirs"), toArray(libraryDirs));
    o.insert(QStringLiteral("dependencies"), toArray(dependencies));
    o.insert(QStringLiteral("cxxStandard"), cxxStandard);
    o.insert(QStringLiteral("cStandard"), cStandard);
    o.insert(QStringLiteral("warningLevel"), warningLevel);
    o.insert(QStringLiteral("warningsAsErrors"), warningsAsErrors);
    o.insert(QStringLiteral("outputDir"), outputDir);
    o.insert(QStringLiteral("intermediateDir"), intermediateDir);
    o.insert(QStringLiteral("targetName"), targetName);
    o.insert(QStringLiteral("debugArguments"), debugArguments);
    o.insert(QStringLiteral("workingDirectory"), workingDirectory);
    QJsonObject cfgs;
    for (auto it = configurations.cbegin(); it != configurations.cend(); ++it) {
        const BuildConfiguration &bc = it.value();
        cfgs.insert(it.key(), QJsonObject{
                                  {QStringLiteral("optimization"), bc.optimization},
                                  {QStringLiteral("debugInfo"), bc.debugInfo},
                                  {QStringLiteral("defines"), toArray(bc.defines)},
                                  {QStringLiteral("extraCompilerFlags"), bc.extraCompilerFlags},
                                  {QStringLiteral("extraLinkerFlags"), bc.extraLinkerFlags},
                                  {QStringLiteral("sanitizers"), bc.sanitizers},
                              });
    }
    o.insert(QStringLiteral("configurations"), cfgs);

    QFile f(filePath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error)
            *error = f.errorString();
        return false;
    }
    f.write(QJsonDocument(o).toJson(QJsonDocument::Indented));
    return true;
}

// ---------------------------------------------------------------- Solution

Solution::Solution(QObject *parent)
    : QObject(parent)
{
}

Solution::~Solution() = default;

Project *Solution::project(const QString &n) const
{
    for (const auto &p : m_projects)
        if (p->name == n)
            return p.get();
    return nullptr;
}

Project *Solution::projectForFile(const QString &absPath) const
{
    for (const auto &p : m_projects)
        if (p->containsFile(absPath))
            return p.get();
    return nullptr;
}

Project *Solution::startup() const
{
    if (Project *p = project(startupProject))
        return p;
    for (const auto &p : m_projects)
        if (p->type == Project::Type::Application)
            return p.get();
    return m_projects.empty() ? nullptr : m_projects.front().get();
}

QString Solution::directory() const
{
    return QFileInfo(filePath).absolutePath();
}

Project *Solution::addProject(std::unique_ptr<Project> p)
{
    Project *raw = p.get();
    m_projects.push_back(std::move(p));
    if (startupProject.isEmpty())
        startupProject = raw->name;
    emit changed();
    return raw;
}

bool Solution::removeProject(const QString &n)
{
    for (auto it = m_projects.begin(); it != m_projects.end(); ++it) {
        if ((*it)->name == n) {
            m_projects.erase(it);
            if (startupProject == n)
                startupProject = m_projects.empty() ? QString() : m_projects.front()->name;
            emit changed();
            return true;
        }
    }
    return false;
}

QVector<Project *> Solution::buildOrder(const QVector<Project *> &subset) const
{
    // Depth-first topological sort; cycles are broken silently.
    QVector<Project *> order;
    QSet<Project *> visited, inStack;
    std::function<void(Project *)> visit = [&](Project *p) {
        if (!p || visited.contains(p) || inStack.contains(p))
            return;
        inStack.insert(p);
        for (const QString &d : p->dependencies)
            visit(project(d));
        inStack.remove(p);
        visited.insert(p);
        order.append(p);
    };
    if (subset.isEmpty()) {
        for (const auto &p : m_projects)
            visit(p.get());
    } else {
        for (Project *p : subset)
            visit(p);
    }
    return order;
}

bool Solution::load(const QString &path, QString *error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = f.errorString();
        return false;
    }
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &pe);
    if (!doc.isObject()) {
        if (error)
            *error = tr("Invalid solution file: %1").arg(pe.errorString());
        return false;
    }
    const QJsonObject o = doc.object();
    filePath = QFileInfo(path).absoluteFilePath();
    name = o.value(QStringLiteral("name")).toString(QFileInfo(path).completeBaseName());
    startupProject = o.value(QStringLiteral("startupProject")).toString();
    const QStringList cfgs = toList(o.value(QStringLiteral("configurations")));
    if (!cfgs.isEmpty())
        configurationNames = cfgs;
    const QStringList plats = toList(o.value(QStringLiteral("platforms")));
    if (!plats.isEmpty())
        platformNames = plats;
    m_projects.clear();
    QStringList failures;
    for (const QString &rel : toList(o.value(QStringLiteral("projects")))) {
        auto p = std::make_unique<Project>();
        QString err;
        if (p->load(QDir(directory()).absoluteFilePath(rel), &err))
            m_projects.push_back(std::move(p));
        else
            failures << rel + QStringLiteral(": ") + err;
    }
    folderMode = false;
    if (error && !failures.isEmpty())
        *error = failures.join(u'\n');
    emit changed();
    return true;
}

bool Solution::save(QString *error)
{
    if (folderMode)
        return true;
    QJsonObject o;
    o.insert(QStringLiteral("format"), QStringLiteral("Visual Studio Linux Solution"));
    o.insert(QStringLiteral("version"), 1);
    o.insert(QStringLiteral("name"), name);
    o.insert(QStringLiteral("startupProject"), startupProject);
    o.insert(QStringLiteral("configurations"), toArray(configurationNames));
    o.insert(QStringLiteral("platforms"), toArray(platformNames));
    QStringList rels;
    for (const auto &p : m_projects) {
        rels << QDir(directory()).relativeFilePath(p->filePath);
        QString e;
        if (!p->save(&e)) {
            if (error)
                *error = e;
            return false;
        }
    }
    o.insert(QStringLiteral("projects"), toArray(rels));
    QFile f(filePath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error)
            *error = f.errorString();
        return false;
    }
    f.write(QJsonDocument(o).toJson(QJsonDocument::Indented));
    return true;
}

bool Solution::openFolder(const QString &dir)
{
    const QFileInfo fi(dir);
    if (!fi.isDir())
        return false;
    m_projects.clear();
    folderMode = true;
    name = fi.fileName();
    filePath = fi.absoluteFilePath() + u'/' + name + QStringLiteral(".nsln");
    auto p = std::make_unique<Project>();
    p->name = name;
    p->filePath = fi.absoluteFilePath() + u'/' + name + QStringLiteral(".nproj");
    p->outputDir = QStringLiteral("$(ProjectDir)out/$(Configuration)");
    p->intermediateDir = QStringLiteral("$(ProjectDir)out/obj/$(Configuration)");
    bool anyCpp = false;
    QDirIterator it(fi.absoluteFilePath(), QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    int count = 0;
    while (it.hasNext() && count < 5000) {
        const QString f = it.next();
        const QString rel = QDir(fi.absoluteFilePath()).relativeFilePath(f);
        if (rel.startsWith(u'.') || rel.contains(QStringLiteral("/.")) || rel.startsWith(QStringLiteral("out/"))
            || rel.startsWith(QStringLiteral("build/")))
            continue;
        if (!Project::isCompilable(f) && !Project::isHeader(f) && !rel.endsWith(QStringLiteral(".txt"))
            && !rel.endsWith(QStringLiteral(".md")) && !rel.endsWith(QStringLiteral("Makefile")))
            continue;
        p->files.append({rel, Project::filterForFile(f)});
        if (QFileInfo(f).suffix() != u"c" && Project::isCompilable(f))
            anyCpp = true;
        ++count;
    }
    p->language = anyCpp || p->files.isEmpty() ? Project::Language::Cpp : Project::Language::C;
    p->ensureDefaultConfigurations();
    startupProject = p->name;
    m_projects.push_back(std::move(p));
    emit changed();
    return true;
}
