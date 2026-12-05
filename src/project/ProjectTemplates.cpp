#include "ProjectTemplates.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

namespace {

bool writeFile(const QString &path, const QString &content, QString *error)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    if (QFile::exists(path)) {
        if (error)
            *error = QObject::tr("A file named '%1' already exists.").arg(QFileInfo(path).fileName());
        return false;
    }
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        if (error)
            *error = f.errorString();
        return false;
    }
    f.write(content.toUtf8());
    return true;
}

QString identifierFrom(const QString &name)
{
    QString id;
    for (QChar c : name)
        id += (c.isLetterOrNumber() || c == u'_') ? c : u'_';
    if (id.isEmpty() || id.at(0).isDigit())
        id.prepend(u'_');
    return id;
}

const char *const kConsoleCpp = R"(// %1.cpp : This file contains the 'main' function. Program execution begins and ends there.
//

#include <iostream>

int main()
{
    std::cout << "Hello World!\n";
}

// Run program: Ctrl + F5 or Debug > Start Without Debugging menu
// Debug program: F5 or Debug > Start Debugging menu

// Tips for Getting Started:
//   1. Use the Solution Explorer window to add/manage files
//   2. Use the Output window to see build output and other messages
//   3. Use the Error List window to view errors
//   4. Go to Project > Add New Item to create new code files, or Project > Add Existing Item to add existing code files to the project
//   5. In the future, to open this project again, go to File > Open > Project and select the .nsln file
)";

const char *const kConsoleC = R"(/* %1.c : This file contains the 'main' function. Program execution begins and ends there. */

#include <stdio.h>

int main(void)
{
    printf("Hello World!\n");
    return 0;
}
)";

} // namespace

namespace ProjectTemplates {

const QVector<ProjectTemplate> &all()
{
    static const QVector<ProjectTemplate> t = {
        {QStringLiteral("console-cpp"), QStringLiteral("Console App"),
         QStringLiteral("Run code in a Linux terminal. Prints \"Hello World\" by default."),
         QStringLiteral("project-cpp"), {QStringLiteral("C++"), QStringLiteral("Linux"), QStringLiteral("Console")},
         QStringLiteral("C++"), Project::Type::Application},
        {QStringLiteral("empty-cpp"), QStringLiteral("Empty Project"),
         QStringLiteral("Start from scratch with C++ for Linux. Provides no starting files."),
         QStringLiteral("project-cpp"), {QStringLiteral("C++"), QStringLiteral("Linux"), QStringLiteral("Console")},
         QStringLiteral("C++"), Project::Type::Application},
        {QStringLiteral("console-c"), QStringLiteral("Console App (C)"),
         QStringLiteral("Run C code in a Linux terminal, compiled with gcc."),
         QStringLiteral("project-c"), {QStringLiteral("C"), QStringLiteral("Linux"), QStringLiteral("Console")},
         QStringLiteral("C"), Project::Type::Application},
        {QStringLiteral("staticlib-cpp"), QStringLiteral("Static Library"),
         QStringLiteral("Build a static library (.a) that can be linked into other projects."),
         QStringLiteral("project-lib"), {QStringLiteral("C++"), QStringLiteral("Linux"), QStringLiteral("Library")},
         QStringLiteral("C++"), Project::Type::StaticLibrary},
        {QStringLiteral("sharedlib-cpp"), QStringLiteral("Shared Library"),
         QStringLiteral("Build a shared object (.so) that exports functions to other programs."),
         QStringLiteral("project-lib"), {QStringLiteral("C++"), QStringLiteral("Linux"), QStringLiteral("Library")},
         QStringLiteral("C++"), Project::Type::SharedLibrary},
    };
    return t;
}

const ProjectTemplate *find(const QString &id)
{
    for (const auto &t : all())
        if (t.id == id)
            return &t;
    return nullptr;
}

std::unique_ptr<Project> createProjectFiles(const ProjectTemplate &t, const QString &projectName,
                                            const QString &projectDir, QString *error)
{
    auto p = std::make_unique<Project>();
    p->name = projectName;
    p->filePath = projectDir + u'/' + projectName + QStringLiteral(".nproj");
    p->type = t.type;
    p->language = t.language == u"C" ? Project::Language::C : Project::Language::Cpp;
    p->ensureDefaultConfigurations();
    QDir().mkpath(projectDir);
    const QString id = identifierFrom(projectName);

    auto add = [&](const QString &rel, const QString &content) {
        if (!writeFile(projectDir + u'/' + rel, content, error))
            return false;
        p->files.append({rel, Project::filterForFile(rel)});
        return true;
    };

    bool ok = true;
    if (t.id == u"console-cpp") {
        ok = add(projectName + QStringLiteral(".cpp"), QString::fromUtf8(kConsoleCpp).arg(projectName));
    } else if (t.id == u"console-c") {
        ok = add(projectName + QStringLiteral(".c"), QString::fromUtf8(kConsoleC).arg(projectName));
    } else if (t.id == u"staticlib-cpp" || t.id == u"sharedlib-cpp") {
        const bool shared = t.id == u"sharedlib-cpp";
        const QString api = shared ? id.toUpper() + QStringLiteral("_API ") : QString();
        QString header = QStringLiteral("#pragma once\n\n");
        if (shared)
            header += QStringLiteral("#define %1_API __attribute__((visibility(\"default\")))\n\n").arg(id.toUpper());
        header += QStringLiteral("namespace %1\n{\n    %2int add(int a, int b);\n}\n").arg(id, api);
        ok = add(QStringLiteral("pch.h"), QStringLiteral("#pragma once\n\n// Add headers that you want to pre-compile here\n"))
             && add(projectName + QStringLiteral(".h"), header)
             && add(projectName + QStringLiteral(".cpp"),
                    QStringLiteral("#include \"pch.h\"\n#include \"%1.h\"\n\nnamespace %2\n{\n    int add(int a, int b)\n    {\n        return a + b;\n    }\n}\n")
                        .arg(projectName, id));
    }
    if (!ok)
        return nullptr;
    QString err;
    if (!p->save(&err)) {
        if (error)
            *error = err;
        return nullptr;
    }
    return p;
}

QString create(const ProjectTemplate &t, const QString &projectName, const QString &location,
               const QString &solutionName, bool sameDirectory, QString *error)
{
    const QString solDir = location + u'/' + (sameDirectory ? projectName : solutionName);
    const QString projDir = sameDirectory ? solDir : solDir + u'/' + projectName;
    const QString solPath = solDir + u'/' + (sameDirectory ? projectName : solutionName) + QStringLiteral(".nsln");
    if (QFile::exists(solPath)) {
        if (error)
            *error = QObject::tr("A solution already exists at %1").arg(solPath);
        return {};
    }
    auto project = createProjectFiles(t, projectName, projDir, error);
    if (!project)
        return {};
    Solution sol;
    sol.name = sameDirectory ? projectName : solutionName;
    sol.filePath = solPath;
    sol.addProject(std::move(project));
    // .gitignore that keeps build output out of version control.
    QFile gi(solDir + QStringLiteral("/.gitignore"));
    if (!gi.exists() && gi.open(QIODevice::WriteOnly))
        gi.write("bin/\nobj/\nout/\n*.o\n*.d\n");
    if (!sol.save(error))
        return {};
    return solPath;
}

const QVector<ItemTemplate> &items()
{
    static const QVector<ItemTemplate> t = {
        {QStringLiteral("cpp"), QStringLiteral("C++ File (.cpp)"), QStringLiteral("Creates a file containing C++ source code"),
         QStringLiteral("file-cpp"), QStringLiteral("cpp")},
        {QStringLiteral("h"), QStringLiteral("Header File (.h)"), QStringLiteral("Creates a C++ header file"),
         QStringLiteral("file-h"), QStringLiteral("h")},
        {QStringLiteral("class"), QStringLiteral("C++ Class"), QStringLiteral("Creates a header and source file pair for a new class"),
         QStringLiteral("class"), QStringLiteral("")},
        {QStringLiteral("c"), QStringLiteral("C File (.c)"), QStringLiteral("Creates a file containing C source code"),
         QStringLiteral("file-c"), QStringLiteral("c")},
        {QStringLiteral("txt"), QStringLiteral("Text File (.txt)"), QStringLiteral("A blank text file"),
         QStringLiteral("file-text"), QStringLiteral("txt")},
        {QStringLiteral("makefile"), QStringLiteral("Makefile"), QStringLiteral("A GNU make build script"),
         QStringLiteral("file-text"), QStringLiteral("")},
    };
    return t;
}

QStringList createItem(const ItemTemplate &t, const QString &rawName, const QString &dir, QString *error)
{
    QString name = rawName.trimmed();
    if (name.isEmpty()) {
        if (error)
            *error = QObject::tr("Please enter a name.");
        return {};
    }
    if (t.id == u"class") {
        const QString base = QFileInfo(name).completeBaseName();
        const QString cls = identifierFrom(base);
        const QString h = dir + u'/' + base + QStringLiteral(".h");
        const QString cpp = dir + u'/' + base + QStringLiteral(".cpp");
        if (!writeFile(h, QStringLiteral("#pragma once\n\nclass %1\n{\npublic:\n    %1();\n    ~%1();\n\nprivate:\n};\n").arg(cls), error))
            return {};
        if (!writeFile(cpp, QStringLiteral("#include \"%1.h\"\n\n%2::%2()\n{\n}\n\n%2::~%2()\n{\n}\n").arg(base, cls), error))
            return {h};
        return {h, cpp};
    }
    if (!t.extension.isEmpty() && QFileInfo(name).suffix().isEmpty())
        name += u'.' + t.extension;
    QString content;
    if (t.id == u"h")
        content = QStringLiteral("#pragma once\n");
    else if (t.id == u"makefile")
        content = QStringLiteral("CXX ?= g++\nCXXFLAGS ?= -std=c++20 -O2 -Wall\n\nall:\n\t$(CXX) $(CXXFLAGS) *.cpp -o app\n");
    const QString path = dir + u'/' + name;
    if (!writeFile(path, content, error))
        return {};
    return {path};
}

} // namespace ProjectTemplates
