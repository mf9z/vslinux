# Contributing to Visual Studio Linux

Thanks for helping! A few guidelines keep the project easy to work on.

## Getting started

```bash
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
```

The debug preset turns off LTO for faster links. `compile_commands.json` is
generated in the build directory for clangd and other tools.

## Code style

- C++20, Qt 6. Format with the repository's `.clang-format` (`clang-format -i`).
- Use `QStringLiteral` for string literals in hot paths, and prefer
  `QStringView` / `QLatin1String` when no allocation is needed.
- No `Q_FOREACH`/`foreach` (the build defines `QT_NO_FOREACH`).
- Keep work off the UI thread: anything that touches many files goes through
  `QtConcurrent`; external tools run as `QProcess`es.
- Every colour must come from a theme role. Never hard-code a colour in a
  widget. New roles go in `Theme::roles()` and **every** built-in theme
  (`tst_theme` checks this).
- Icons are original SVGs in `resources/icons`. Draw glyphs in `#424242` so
  they recolour with the theme, then run `scripts/gen-qrc.py`.

## Tests

- Unit tests live in `tests/` (QtTest). Add one for any parser, model or
  algorithm change.
- `tst_buildmanager` and `tst_debugger` drive the real GCC and GDB. They skip
  themselves when the tools are missing.

## Pull requests

- Keep PRs focused. Describe the user-visible change, and include a screenshot
  for UI work (`scripts/screenshots.sh` regenerates the ones in `docs/images`).
- Make sure `ctest` passes and the build has no new warnings.

## Trademarks

Visual Studio Linux imitates the look and workflow of Visual Studio 2022, but all of
its artwork is original. Do not add Microsoft logos, product icons or other
Microsoft artwork. "Visual Studio" is a trademark of Microsoft Corporation;
the project is not affiliated with or endorsed by Microsoft.
