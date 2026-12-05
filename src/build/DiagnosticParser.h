#pragma once

#include "Diagnostic.h"

#include <QString>
#include <optional>

// Parses GCC / ld diagnostic lines, e.g.
//   main.cpp:5:10: error: 'foo' was not declared in this scope
//   main.cpp:3:9: warning: unused variable 'x' [-Wunused-variable]
//   /usr/bin/ld: main.o: in function `main': ... undefined reference to `bar()'
namespace DiagnosticParser {

// workingDir resolves relative paths; stdinName replaces "<stdin>".
std::optional<Diagnostic> parseLine(const QString &line, const QString &workingDir = {},
                                    const QString &stdinName = {});

// Strips ANSI colour escape sequences.
QString stripAnsi(const QString &s);

} // namespace DiagnosticParser
