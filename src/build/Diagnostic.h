#pragma once

#include <QMetaType>
#include <QString>

struct Diagnostic
{
    enum class Severity { Error, Warning, Note };

    Severity severity = Severity::Error;
    QString code;    // e.g. "-Wunused-variable", "LNK", "GCC"
    QString message;
    QString file;    // absolute where possible
    QString project;
    int line = 0;    // 1-based, 0 = unknown
    int column = 0;  // 1-based, 0 = unknown
    bool live = false; // produced by the background analyzer ("IntelliSense")

    bool operator==(const Diagnostic &o) const
    {
        return severity == o.severity && message == o.message && file == o.file && line == o.line
               && column == o.column;
    }
};

Q_DECLARE_METATYPE(Diagnostic)
