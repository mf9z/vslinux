<div align="center">

<img src="resources/icons/app/vslinux.svg" width="96" alt="Visual Studio Linux logo">

# Visual Studio Linux

**A Visual Studio 2022–style C/C++ IDE for Linux, powered by GCC and GDB.**

[![CI](https://github.com/vslinux/vslinux/actions/workflows/ci.yml/badge.svg)](https://github.com/vslinux/vslinux/actions/workflows/ci.yml)
![C++20](https://img.shields.io/badge/C%2B%2B-20-blue)
![Qt 6](https://img.shields.io/badge/Qt-6-41cd52)
![License: MIT](https://img.shields.io/badge/license-MIT-green)

<img src="docs/images/main-dark.png" alt="Visual Studio Linux main window (Dark theme)">

</div>

Visual Studio Linux recreates the Visual Studio 2022 workflow on Linux: solutions and
projects, Solution Explorer, a Debug/Release × x64/x86 toolbar, **F5** to build
and debug, the Error List, Locals, Watch and Call Stack windows, and the same
keyboard shortcuts. GCC compiles, GDB debugs, and everything is a
native Qt 6 application with no Electron or web runtime.

> Visual Studio Linux is an independent open-source project. It is not affiliated with
> or endorsed by Microsoft. "Visual Studio" is a trademark of Microsoft Corporation.
> All icons and artwork in this repository are original.

## Quick Run

Got a single `main.cpp` and just want to see it run? Open it (**File > Open >
File**, or `vslinux main.cpp`) and press **▶ Quick Run** on the toolbar
(`Ctrl+Alt+N`). It compiles that one file with g++ (gcc for `.c`) and runs it,
whether or not a solution is open. Compiler errors go to the Error List, and
the program runs in a terminal, or in the Output window if no terminal emulator
is installed. **Quick Debug Current File** (Debug menu, or right-click in the
editor) does the same under the debugger.

![Quick Run](docs/images/quick-run.png)

## Features

| | |
|---|---|
| **Start window** | Open recent, clone a repository, open a solution or folder, or create a new project from templates (Console App, Empty Project, C Console App, Static and Shared Library). |
| **Solutions & projects** | `.nsln` / `.nproj` JSON files with filters (Source Files, Header Files, ...), project dependencies, startup project, and per-configuration settings. You can also open any folder. |
| **Editor** | Fast C/C++ highlighting, line numbers, change-tracking margin, outlining (code folding), structure guides, bracket matching, reference highlighting, auto-pairs, smart indent, multi-key chords (`Ctrl+K, Ctrl+C`), zoom, bookmarks, a navigation bar (project / scope / member), find & replace with regex, and code completion. |
| **Live squiggles** | The buffer runs through `g++ -fsyntax-only` in the background, with the owning project's flags. Errors and warnings appear as squiggles and in the Error List as you type. |
| **Build system** | An incremental, parallel GCC build: one compiler per translation unit, header dependency tracking via `-MMD`, a flags fingerprint that triggers a rebuild when options change, VS-style `1>` output, and a summary line. Debug/Release, x64/x86 (`-m32`), sanitizers, warning levels, `-Werror`, static/shared libraries. |
| **Quick Run** | One click (or `Ctrl+Alt+N`) compiles and runs the file you are editing, with no project needed. |
| **Debugger** | GDB/MI backend: breakpoints (with enable/disable), Step Over/Into/Out, Run To Cursor, Break All, Restart, data tips on hover, Autos and Locals (changed values in red), Watch, Call Stack with `[External Code]` collapsing, search (`Ctrl+E`) in every debugger window, an "Exception Unhandled" dialog for signals, and the program running in an external terminal. |
| **Tool windows** | Solution Explorer, Properties, Output, Error List, Task List (`TODO`/`FIXME`/`HACK`), Find Results, integrated Terminal, Autos, Locals, Watch, Call Stack, Breakpoints. Dockable and tabbed, with separate design-time and debug layouts. |
| **Search** | `Ctrl+Q` feature search over every command, Find in Files (solution / project / open documents / folder), and Solution Explorer search (`Ctrl+;`). |
| **Theming** | Dark, Light, Blue, Midnight Purple and High Contrast themes, plus a full **theme editor** (Tools > Themes) with live preview, 94 colour roles, bold/italic for syntax, and import/export. |
| **Analyze** | *Run Code Analysis* rebuilds with GCC's static analyzer (`-fanalyzer`). |

## Screenshots

| Debugging | Theme editor |
|---|---|
| ![Debugging](docs/images/debugging.png) | ![Themes](docs/images/themes.png) |
| **Start window** | **Create a new project** |
| ![Start window](docs/images/start-window.png) | ![New project](docs/images/new-project.png) |
| **Light theme** | **Blue theme** |
| ![Light](docs/images/main-light.png) | ![Blue](docs/images/main-blue.png) |

## Performance

Native C++20, `-O3` + LTO, and nothing slow on the UI thread. Measured with
[`scripts/benchmark.py`](scripts/benchmark.py); details and method in
[docs/PERFORMANCE.md](docs/PERFORMANCE.md):

Measured on 12th Gen Intel(R) Core(TM) i9-12900K, Linux 7.3.7-2-cachyos, g++ (GCC) 16.2.1 20261122, Release build (-O3, LTO), offscreen platform.

| Metric | Result |
|---|---|
| Startup to first frame, main window + demo solution (median of 15) | 100 ms |
| Startup to first frame, start window (median of 15) | 70 ms |
| Peak memory (max RSS), demo solution open | 110 MB |
| Executable size | 2.4 MB |
| C++ lexer throughput | 490.99 MB/s |
| C++ lexer, lines | 8.19 M lines/s |
| Highlight a 20,000-line file | 22.78 ms |
| Open a 20,000-line file in the editor (incl. first paint) | 56.22 ms |
| Keystroke in a 20,000-line file (edit + re-highlight + repaint) | 2.51 ms |
| GCC diagnostic parsing | 1.76 M lines/s |
| GDB/MI record parsing | 271.26 k records/s |
| Construct and paint the main window (in-process) | 40.97 ms |
| Switch theme (restyle + repaint the whole IDE) | 70.52 ms |

## Building

Requirements: GCC 11+ (C++20), CMake 3.21+, Ninja, and Qt 6.4+ (Widgets, Svg,
Concurrent; Test for the tests). At runtime, GDB is needed for debugging.

```bash
# Arch / CachyOS / Manjaro
sudo pacman -S --needed base-devel cmake ninja qt6-base qt6-svg gdb
# Debian / Ubuntu 24.04+
sudo apt install build-essential cmake ninja-build qt6-base-dev libqt6svg6-dev libgl1-mesa-dev gdb
# Fedora
sudo dnf install gcc-c++ cmake ninja-build qt6-qtbase-devel qt6-qtsvg-devel gdb
```

```bash
cmake --preset release          # Release, -O3 + LTO, Ninja, g++
cmake --build --preset release
ctest --preset release          # unit + integration tests
./build/release/src/vslinux                    # start window
./build/release/src/vslinux path/to/main.cpp   # open a file, then press Quick Run
```

Install system-wide (desktop entry and icon included):

```bash
sudo cmake --install build/release
```

See [docs/BUILDING.md](docs/BUILDING.md) for options (`VSL_NATIVE`,
`VSL_ENABLE_LTO`, `VSL_BUILD_TESTS`) and packaging.

## Keyboard shortcuts

The VS defaults you already know:

| Action | Keys | Action | Keys |
|---|---|---|---|
| Start Debugging / Continue | `F5` | Toggle Breakpoint | `F9` |
| Start Without Debugging | `Ctrl+F5` | Step Over / Into / Out | `F10` / `F11` / `Shift+F11` |
| Stop Debugging | `Shift+F5` | Run To Cursor | `Ctrl+F10` |
| Restart | `Ctrl+Shift+F5` | Build Solution | `Ctrl+Shift+B` |
| Compile file | `Ctrl+F7` | Feature search | `Ctrl+Q` |
| **Quick Run current file** | `Ctrl+Alt+N` | Autos window | `Ctrl+Alt+V, A` |
| Comment / Uncomment | `Ctrl+K, Ctrl+C` / `Ctrl+K, Ctrl+U` | Format Document | `Ctrl+K, Ctrl+D` |
| Quick Find / Replace | `Ctrl+F` / `Ctrl+H` | Find in Files | `Ctrl+Shift+F` |
| Go To Line | `Ctrl+G` | Navigate Backward / Forward | `Ctrl+-` / `Ctrl+Shift+-` |
| Toggle Bookmark | `Ctrl+K, Ctrl+K` | Toggle Outlining | `Ctrl+M, Ctrl+M` |
| Solution Explorer | `Ctrl+Alt+L` | Properties | `F4` |
| Error List | `Ctrl+\, Ctrl+E` | Terminal | ``Ctrl+` `` |
| Move line up / down | `Alt+↑` / `Alt+↓` | Duplicate line | `Ctrl+D` |

**Help > Keyboard Shortcuts** lists all of them.

## Theming

Pick a theme under **Tools > Options > Environment > General**, or edit one under
**Tools > Themes**. Themes are small JSON files that can inherit from another
theme:

```json
{
  "name": "My Theme",
  "type": "dark",
  "inherits": "Dark",
  "colors": {
    "accent": "#C586C0",
    "statusBar": "#68217A",
    "syntax.keyword": "#C586C0 bold"
  }
}
```

User themes live in `~/.local/share/VisualStudioLinux/VisualStudioLinux/themes/`. The full role
reference is in [docs/THEMING.md](docs/THEMING.md).

## Project layout

```
src/
  core/      settings, themes, icon provider
  project/   solution/project model, templates
  build/     GCC build engine, diagnostics parser, live analyzer, runner
  debug/     GDB/MI parser and debugger, breakpoints
  editor/    lexer, highlighter, code editor, completion, find bar, tabs
  panels/    Solution Explorer, Output, Error List, Properties, debug windows...
  dialogs/   start window, new project, options + theme editor, properties...
  ui/        main window, title bar, feature search
resources/   SVG icons, built-in themes
tests/       QtTest unit tests + GCC/GDB integration tests
examples/    a demo solution
```

[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) explains how the pieces fit and
where the performance work went.

## Contributing

Issues and pull requests are welcome. Please read
[CONTRIBUTING.md](CONTRIBUTING.md) first.

## License

[MIT](LICENSE)
