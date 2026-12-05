#include "DiagnosticParser.h"

#include <QDir>
#include <QRegularExpression>

namespace DiagnosticParser {

QString stripAnsi(const QString &s)
{
    if (!s.contains(QChar(0x1b)))
        return s;
    static const QRegularExpression re(QStringLiteral("\x1b\\[[0-9;?]*[A-Za-z]|\x1b\\][^\x07]*\x07"));
    QString out = s;
    out.remove(re);
    return out;
}

std::optional<Diagnostic> parseLine(const QString &rawLine, const QString &workingDir, const QString &stdinName)
{
    const QString line = stripAnsi(rawLine);
    // file:line:col: severity: message [-Wflag]
    static const QRegularExpression gcc(QStringLiteral(
        R"(^(.+?):(\d+)(?::(\d+))?:\s+(fatal error|error|warning|note):\s+(.*?)(?:\s+\[(-W[^\]]+|-fpermissive)\])?$)"));
    // Linker: "/usr/bin/ld: file.o: in function ...: undefined reference" or "file.cpp:(.text+0x1a): undefined ..."
    static const QRegularExpression ldSrc(QStringLiteral(R"(^(.+?):(\d+):\s+(undefined reference to .*|multiple definition of .*)$)"));
    static const QRegularExpression ldAny(QStringLiteral(R"(^(?:.*/)?(?:ld|ld\.bfd|ld\.gold|mold|ld\.lld)(?::\s+(.*?))?:\s+(.*)$)"));
    static const QRegularExpression collect(QStringLiteral(R"(^collect2: error: (.*)$)"));

    auto resolve = [&](QString f) {
        if (f == u"<stdin>" && !stdinName.isEmpty())
            return stdinName;
        if (!workingDir.isEmpty() && !QDir::isAbsolutePath(f))
            f = QDir(workingDir).absoluteFilePath(f);
        return QDir::cleanPath(f);
    };

    if (auto m = gcc.match(line); m.hasMatch()) {
        Diagnostic d;
        d.file = resolve(m.captured(1));
        d.line = m.captured(2).toInt();
        d.column = m.captured(3).toInt();
        const QString sev = m.captured(4);
        d.severity = sev == u"warning" ? Diagnostic::Severity::Warning
                     : sev == u"note"  ? Diagnostic::Severity::Note
                                       : Diagnostic::Severity::Error;
        d.message = m.captured(5);
        d.code = m.captured(6);
        if (d.code.isEmpty())
            d.code = d.severity == Diagnostic::Severity::Error ? QStringLiteral("GCC") : QString();
        return d;
    }
    if (auto m = ldSrc.match(line); m.hasMatch()) {
        Diagnostic d;
        d.file = resolve(m.captured(1));
        d.line = m.captured(2).toInt();
        d.message = m.captured(3);
        d.code = QStringLiteral("LNK");
        return d;
    }
    if (line.contains(QLatin1String("undefined reference to")) || line.contains(QLatin1String("cannot find -l"))
        || line.contains(QLatin1String("multiple definition of"))) {
        Diagnostic d;
        d.code = QStringLiteral("LNK");
        const auto m = ldAny.match(line);
        d.message = m.hasMatch() ? m.captured(2) : line;
        if (m.hasMatch() && !m.captured(1).isEmpty() && !m.captured(1).startsWith(u'/'))
            d.file = m.captured(1);
        return d;
    }
    if (auto m = collect.match(line); m.hasMatch()) {
        Diagnostic d;
        d.code = QStringLiteral("LNK");
        d.message = m.captured(1);
        return d;
    }
    return std::nullopt;
}

} // namespace DiagnosticParser
