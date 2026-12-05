#pragma once

#include "Solution.h"

#include <QString>
#include <QStringList>
#include <QVector>

struct ProjectTemplate
{
    QString id;
    QString name;
    QString description;
    QString icon;
    QStringList tags; // shown as chips, used by the filters
    QString language; // "C++" or "C"
    Project::Type type = Project::Type::Application;
};

struct ItemTemplate
{
    QString id;
    QString name;
    QString description;
    QString icon;
    QString extension; // default extension for the name box
};

namespace ProjectTemplates {

const QVector<ProjectTemplate> &all();
const ProjectTemplate *find(const QString &id);

// Creates the project on disk (and a solution, unless addToSolution is set).
// Returns the path of the .nsln (or .nproj when adding) or empty on error.
QString create(const ProjectTemplate &t, const QString &projectName, const QString &location,
               const QString &solutionName, bool sameDirectory, QString *error = nullptr);
std::unique_ptr<Project> createProjectFiles(const ProjectTemplate &t, const QString &projectName,
                                            const QString &projectDir, QString *error);

const QVector<ItemTemplate> &items();
// Writes the item and returns the created file paths (a class creates two).
QStringList createItem(const ItemTemplate &t, const QString &name, const QString &directory,
                       QString *error = nullptr);

} // namespace ProjectTemplates
