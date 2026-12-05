#pragma once

#include <QString>
#include <QVariant>

// Minimal GDB/MI output parser.
//   result record:  [token]^done,bkpt={number="1",line="5"}
//   async record:   *stopped,reason="breakpoint-hit",frame={...}
//   stream record:  ~"text\n"  @"target output"  &"log"
// Tuples become QVariantMap, lists QVariantList, constants QString.
struct MiRecord
{
    enum class Kind { Result, ExecAsync, StatusAsync, NotifyAsync, Console, Target, Log, Prompt, Unknown };
    Kind kind = Kind::Unknown;
    int token = -1;
    QString cls;        // "done", "error", "stopped", "running", ...
    QVariantMap results;
    QString text;       // stream records / unknown lines

    QVariant value(const QString &path) const; // dotted lookup, e.g. "frame.line"
};

namespace GdbMiParser {
MiRecord parse(const QString &line);
QString unescape(QStringView quoted, qsizetype *consumed = nullptr);
QString escape(const QString &s); // for MI command arguments
} // namespace GdbMiParser
