#pragma once

#include <QMap>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>
#include <memory>

// Per-configuration (Debug / Release / user-defined) compiler settings.
struct BuildConfiguration
{
    QString optimization = QStringLiteral("-O0"); // -O0 -O1 -O2 -O3 -Os -Og
    bool debugInfo = true;
    QStringList defines;
    QString extraCompilerFlags;
    QString extraLinkerFlags;
    bool sanitizers = false; // -fsanitize=address,undefined
};

struct ProjectFile
{
    QString path;   // relative to the project directory
    QString filter; // "Source Files", "Header Files", ...
};

class Project
{
public:
    enum class Type { Application, StaticLibrary, SharedLibrary };
    enum class Language { Cpp, C };

    QString name;
    QString filePath; // absolute path of the .nproj
    Type type = Type::Application;
    Language language = Language::Cpp;
    QVector<ProjectFile> files;
    QStringList includeDirs;
    QStringList defines;
    QStringList libraries;   // e.g. "m", "pthread"
    QStringList libraryDirs;
    QStringList dependencies; // names of other projects in the solution
    QString cxxStandard = QStringLiteral("c++20");
    QString cStandard = QStringLiteral("c17");
    QString warningLevel = QStringLiteral("all"); // none | default | all | extra | pedantic
    bool warningsAsErrors = false;
    QString outputDir = QStringLiteral("$(SolutionDir)bin/$(Configuration)");
    QString intermediateDir = QStringLiteral("$(ProjectDir)obj/$(Configuration)");
    QString targetName = QStringLiteral("$(ProjectName)");
    QString debugArguments;
    QString workingDirectory = QStringLiteral("$(ProjectDir)");
    QMap<QString, BuildConfiguration> configurations;

    QString directory() const;
    QString absolutePath(const QString &rel) const;
    QString relativePath(const QString &abs) const;
    bool containsFile(const QString &absPath) const;
    QStringList sourceFiles() const; // absolute paths of compilable files
    // Expands $(SolutionDir), $(ProjectDir), $(Configuration), $(Platform), $(ProjectName).
    QString expand(const QString &s, const QString &solutionDir, const QString &config,
                   const QString &platform) const;
    QString targetPath(const QString &solutionDir, const QString &config, const QString &platform) const;
    BuildConfiguration configuration(const QString &name) const;

    bool load(const QString &path, QString *error = nullptr);
    bool save(QString *error = nullptr) const;

    static QString filterForFile(const QString &path);
    static bool isCompilable(const QString &path);
    static bool isHeader(const QString &path);
    static QString typeName(Type t);
    void ensureDefaultConfigurations();
};

class Solution : public QObject
{
    Q_OBJECT
public:
    explicit Solution(QObject *parent = nullptr);
    ~Solution() override;

    QString name;
    QString filePath; // .nsln; empty for "open folder" mode
    QString startupProject;
    QStringList configurationNames = {QStringLiteral("Debug"), QStringLiteral("Release")};
    QStringList platformNames = {QStringLiteral("x64"), QStringLiteral("x86")};
    bool folderMode = false;

    const std::vector<std::unique_ptr<Project>> &projects() const { return m_projects; }
    Project *project(const QString &name) const;
    Project *projectForFile(const QString &absPath) const;
    Project *startup() const;
    QString directory() const;

    Project *addProject(std::unique_ptr<Project> p);
    bool removeProject(const QString &name);
    // Projects ordered so that dependencies build first.
    QVector<Project *> buildOrder(const QVector<Project *> &subset = {}) const;

    bool load(const QString &path, QString *error = nullptr);
    bool save(QString *error = nullptr);
    // Builds a transient solution around a plain directory of sources.
    bool openFolder(const QString &dir);

    // Call after mutating projects so views refresh.
    void notifyChanged() { emit changed(); }

signals:
    void changed();

private:
    std::vector<std::unique_ptr<Project>> m_projects;
};
