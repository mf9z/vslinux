# Architecture

NovaStudio is a single Qt 6 Widgets application. Everything except `main()` is
compiled into the static library `novacore`, so the tests link the same code
the IDE runs.

```
                 ┌──────────────────────── ui/MainWindow ────────────────────────┐
                 │ TitleBar · menus · toolbars · docks · status bar · actions   │
                 └───┬─────────────┬──────────────┬──────────────┬──────────────┘
                     │             │              │              │
               editor/        panels/        dialogs/       project/Solution
          DocumentTabs      Solution Explorer   Start window       │
          EditorView        Error List, Output  New Project        │
          CodeEditor        Locals, Watch, ...  Options/Themes     │
                     │             ▲              │              │
                     ▼             │              │              ▼
              build/LiveAnalyzer   │        core/ThemeManager  build/BuildManager ──► g++ / ld
                     │             │        core/Settings              │
                     └──── DiagnosticParser ◄──────────────────────────┘
                                                              debug/Debugger ──► gdb --interpreter=mi2
```

## Modules

### core
- **Settings**: typed wrappers over `QSettings` with defaults in one table.
- **Theme / ThemeManager**: theme JSON, inheritance, palette, and the generated
  style sheet. See [THEMING.md](THEMING.md).
- **IconProvider**: loads SVGs from resources and recolours them to the theme,
  cached by `(name, colour, size)`.

### project
- **Solution / Project**: the `.nsln` and `.nproj` JSON model, with filters,
  configurations (Debug/Release × x64/x86), dependencies and the startup project.
  Opening a folder builds an in-memory solution.
- **ProjectTemplates**: the New Project and Add New Item templates.

### build
- **BuildManager**: the build engine.
  - Projects are ordered by dependency, then each project's translation units
    compile in parallel (up to `QThread::idealThreadCount()` `g++` processes).
  - Up-to-date checks use the object file's timestamp, the `.d` file that
    `-MMD` writes (header changes), and a hash of the full command line stored
    next to the objects (flag changes).
  - Output is written in VS style (`1>------ Build started: ...`).
  - When there is nothing to do, it finishes synchronously.
- **DiagnosticParser**: turns GCC and linker output into `Diagnostic`s
  (file, line, column, severity, code such as `-Wunused-variable`, project).
- **LiveAnalyzer**: after a short idle period, it runs
  `g++ -fsyntax-only` on the unsaved buffer (via stdin, with `-x c++` and the
  project's flags) and publishes squiggles. A newer request kills the
  running one.
- **Runner**: launches the built program in an external terminal emulator, or
  pipes it into the Output window, with VS's "Press any key to close this
  window" behaviour.

### debug
- **GdbMiParser**: a zero-copy parser for GDB/MI result and async records.
- **Debugger**: drives `gdb --interpreter=mi2`. It has a state machine
  (NotStarted → Running ⇄ Stopped → Exited), and turns `*stopped` records into
  location, locals and stack updates. Locals are compared with the previous
  stop, so changed values show in red.
- **BreakpointStore**: breakpoints by file and line, kept across sessions and
  moved when lines are inserted or removed.

### editor
- **CppLexer**: a hand-written, allocation-free incremental tokenizer. It keeps
  per-block state for multi-line comments and raw strings.
- **CppHighlighter**: a `QSyntaxHighlighter` on top of the lexer, using the
  theme's `syntax.*` formats.
- **CodeEditor**: a `QPlainTextEdit` with the margins (indicator, line numbers,
  change tracking, outlining), structure guides, bracket and reference
  highlighting, squiggles, the debugger's current-line arrow, chords, and
  multi-line editing commands.
- **EditorView**: editor + navigation bar + find bar. **DocumentTabs**: the VS
  tab well.

### ui
- **MainWindow** (`MainWindow.cpp` constructs, `MainWindowActions.cpp` behaves):
  every command is a `QAction` registered by id, so menus, toolbars, feature
  search, and the shortcut list share one source of truth.
- **TitleBar**: the frameless VS 2022 caption with the menu bar inline, plus
  search and the solution name badge.
- **CommandSearch**: the `Ctrl+Q` popup with fuzzy matching over every action.

## Performance notes

- Release builds use `-O3`, LTO, and `QT_USE_QSTRINGBUILDER`. `QT_NO_FOREACH`
  prevents accidental container copies.
- Nothing slow runs on the UI thread. Builds, live analysis, GDB and the
  terminal are separate processes read asynchronously. Find in Files and the
  Task List scan use `QtConcurrent`.
- The lexer works on `QStringView`, and highlighting is incremental per block.
  Editing one line re-highlights only that line, unless the block state changes.
- Live analysis is debounced, and a superseded run is killed rather than
  awaited.
- Icons are rendered once per colour and size. Theme switches regenerate the
  style sheet once and restyle in place.
- Startup reads only the settings and the recent list before showing the
  start window.
