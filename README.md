<div align="center">

<img src="resources/icons/app/vslinux.svg" width="96" alt="">

# vslinux

**Visual Studio Linux. The Visual Studio 2022 way of writing C and C++, on Linux.**

GCC builds it, GDB debugs it, and it looks the part.

**[Build it](#install)** · [Screenshots](#screenshots)

[![Last Commit](https://img.shields.io/github/last-commit/mf9z/vslinux)](https://github.com/mf9z/vslinux/commits/main)
[![Stars](https://img.shields.io/github/stars/mf9z/vslinux?style=flat)](https://github.com/mf9z/vslinux/stargazers)

![Linux](https://img.shields.io/badge/Linux-FCC624?logo=linux&logoColor=black)
![C++20](https://img.shields.io/badge/C%2B%2B20-00599C?logo=cplusplus&logoColor=white)
![Qt 6](https://img.shields.io/badge/Qt_6-41CD52?logo=qt&logoColor=white)
![GCC](https://img.shields.io/badge/GCC-A42E2B?logo=gnu&logoColor=white)
![CMake](https://img.shields.io/badge/CMake-064F8C?logo=cmake&logoColor=white)

</div>

```
Visual Studio Linux

› Start window   open a recent project, clone a repo, open a folder, new project
  Quick Run      one .cpp file, one click: build it and run it
  F5             build the solution and debug it in GDB
```

Solutions, Solution Explorer, Debug/Release and x64/x86 on the toolbar, the
Error List, Autos, Locals, Watch and Call Stack, and the shortcuts your hands
already know. It's a native Qt app, no Electron:

```
┌──────────────────────────────────────────────────────────────────────┐
│ VL  File Edit View Git Project Build Debug ...   Search    -  □  x   │
│ <  >   Debug v   x64 v   > Local GDB Debugger v   >   > Quick Run    │
├───────────────────────────────────────────────┬──────────────────────┤
│ main.cpp  x                                   │ Solution Explorer    │
│  1  #include <iostream>                       │ v Solution 'Demo'    │
│  2                                            │   v Demo             │
│  3  int main()                                │     > Header Files   │
│  4  {                                         │     v Source Files   │
│ >5      std::cout << "Hello World!\n";        │         main.cpp     │
│  6  }                                         │                      │
├───────────────────────────────────────────────┴──────────────────────┤
│ Autos | Locals | Watch 1      Call Stack | Breakpoints | Output      │
├──────────────────────────────────────────────────────────────────────┤
│ Ready                       Ln 5  Ch 9    ^ Add to Source Control    │
└──────────────────────────────────────────────────────────────────────┘
```

## What's in here

| folder                             | what it is | state |
|------------------------------------|------------|-------|
| [`src/ui`](src/ui)                 | the main window, the title bar with its menus, `Ctrl+Q` search | works |
| [`src/editor`](src/editor)         | the code editor: highlighting, folding, completion, find and replace | works |
| [`src/build`](src/build)           | the GCC build engine, live error squiggles, the program runner | works |
| [`src/debug`](src/debug)           | the GDB debugger, spoken to over GDB/MI | works |
| [`src/panels`](src/panels)         | tool windows: Solution Explorer, Output, Error List, Autos, Locals, Watch, Call Stack and more | works |
| [`src/dialogs`](src/dialogs)       | start window, new project, options, the theme editor, project properties | works |
| [`src/project`](src/project)       | solutions (`.nsln`), projects (`.nproj`) and project templates | works |
| [`src/core`](src/core)             | settings, themes, icons | works |
| [`tests`](tests)                   | unit tests, real GCC and GDB integration tests, performance tests | passing |
| [`examples/Demo`](examples/Demo)   | a small solution to open and poke at | |

## Install

One line. It builds from source (a minute or two), installs to `~/.local`
and puts **Visual Studio Linux** in your app menu. No sudo:

```sh
curl -fsSL https://raw.githubusercontent.com/mf9z/vslinux/main/scripts/install.sh | bash
```

That copy keeps itself up to date. A few seconds after it starts, and every
four hours after that, it checks GitHub. When there are new commits it pulls
them, rebuilds at low priority and reinstalls, all in the background. Then
**Restart to update** shows up in the status bar. The bell next to it shows
what's going on, and **Help > Check for Updates** checks right away. Both
can be turned off in **Tools > Options > Environment > General**.

Running the script again updates too. It keeps its clone in
`~/.local/share/vslinux`. To remove everything, delete that folder,
`~/.local/bin/vslinux`, `~/.local/share/applications/vslinux.desktop` and
`~/.local/share/icons/hicolor/scalable/apps/vslinux.svg`.

Or build it by hand, without the updater:

```sh
git clone https://github.com/mf9z/vslinux && cd vslinux
cmake --preset release
cmake --build --preset release
./build/release/src/vslinux
```

On Arch there's also a [`PKGBUILD`](packaging/arch/PKGBUILD) that builds the
latest commit.

### Needs

| what | get it with |
|------|-------------|
| GCC 11+, CMake, Ninja | `sudo pacman -S base-devel cmake ninja` on Arch, `sudo apt install build-essential cmake ninja-build` on Debian or Ubuntu, `sudo dnf install gcc-c++ cmake ninja-build` on Fedora |
| Qt 6.4+ (Widgets, Svg) | `qt6-base qt6-svg` on Arch, `qt6-base-dev libqt6svg6-dev libgl1-mesa-dev` on Debian or Ubuntu, `qt6-qtbase-devel qt6-qtsvg-devel` on Fedora |
| GDB | `gdb`. Only needed for debugging |
| a terminal emulator | optional. Programs open in Konsole, GNOME Terminal, Console, Ptyxis, kitty, Alacritty, WezTerm, foot or Ghostty. Without one, their output goes to the Output window |

## Use

1. Start it. The start window comes first, like in VS: open something recent,
   clone a repository, open a folder or a `.nsln`, or **Create a new project**
   (Console App, Empty Project, C Console App, static or shared library).
   Closing the start window quits, so pick **Continue without code** to get
   straight to the IDE.
2. **F5** builds and starts debugging. **Ctrl+F5** runs without the debugger,
   in a terminal that waits for a key at the end, like VS. **Ctrl+Shift+B**
   builds the solution.
3. **F9** sets a breakpoint. When it's hit you get the yellow arrow, Autos and
   Locals, Watch, Call Stack, and values on hover. **F10**, **F11** and
   **Shift+F11** step.

Errors show up as you type: the file goes through `g++ -fsyntax-only` with the
project's flags after a short pause, and lands in the Error List.

### Quick Run

Got a single `main.cpp` and just want to see it run? Open it
(**File > Open > File**, or `vslinux main.cpp`) and press **Quick Run** on the
toolbar, or `Ctrl+Alt+N`. It builds that one file with g++ (gcc for `.c`) and
runs it, whether a solution is open or not. Compile errors go to the Error List
and nothing runs. **Quick Debug Current File**, in the Debug menu or on right
click in the editor, does the same under GDB.

![Quick Run](docs/images/quick-run.png)

### Shortcuts

The VS defaults:

| action | keys | action | keys |
|---|---|---|---|
| Start Debugging / Continue | `F5` | Toggle Breakpoint | `F9` |
| Start Without Debugging | `Ctrl+F5` | Step Over / Into / Out | `F10` / `F11` / `Shift+F11` |
| Stop Debugging | `Shift+F5` | Run To Cursor | `Ctrl+F10` |
| Restart | `Ctrl+Shift+F5` | Build Solution | `Ctrl+Shift+B` |
| Quick Run current file | `Ctrl+Alt+N` | Compile file | `Ctrl+F7` |
| Search everything | `Ctrl+Q` | Find in Files | `Ctrl+Shift+F` |
| Comment / Uncomment | `Ctrl+K, Ctrl+C` / `Ctrl+K, Ctrl+U` | Format Document | `Ctrl+K, Ctrl+D` |
| Go To Line | `Ctrl+G` | Navigate Back / Forward | `Ctrl+-` / `Ctrl+Shift+-` |
| Solution Explorer | `Ctrl+Alt+L` | Error List | `Ctrl+\, Ctrl+E` |
| Move line up / down | `Alt+Up` / `Alt+Down` | Duplicate line | `Ctrl+D` |

**Help > Keyboard Shortcuts** lists the rest.

### Themes

Dark, Light, Blue, Midnight Purple and High Contrast. **Tools > Themes** is a
theme editor: 94 colours, bold and italic for syntax, a live preview, import
and export. Themes are small JSON files that can inherit from each other. More
in [docs/THEMING.md](docs/THEMING.md).

## How it works

| | |
|---|---|
| build | one `g++` per source file, as many at once as you have cores. Header changes are tracked through GCC's `-MMD` files, and changing a flag rebuilds what it affects |
| live errors | the unsaved buffer goes to `g++ -fsyntax-only` on stdin with the project's flags; a newer edit kills the older run |
| debugger | `gdb --interpreter=mi2`. Breakpoints follow your edits and are kept between sessions |
| projects | `.nsln` and `.nproj` are plain JSON. Or skip them: open a folder, or a single file and Quick Run it |
| UI | Qt 6 Widgets with a frameless VS 2022 title bar, one style sheet generated per theme, original SVG icons recoloured per theme |

The layout of the code is in [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## Performance

Native C++20, built with `-O3` and LTO, and nothing slow on the UI thread. On
an i9-12900K:

| | |
|---|---|
| start to first frame, main window with a solution | 100 ms |
| start to first frame, start window | 70 ms |
| keystroke in a 20,000-line file, repaint included | 2.5 ms |
| open a 20,000-line file | 56 ms |
| switch theme for the whole IDE | 70 ms |
| C++ lexer | 490 MB/s |
| memory with a solution open | 110 MB |
| executable | 2.4 MB |

These are measured headless (Qt's offscreen platform) with a warm disk cache,
and haven't been compared side by side with anything else.
`python3 scripts/benchmark.py` measures them again, and
[docs/PERFORMANCE.md](docs/PERFORMANCE.md) says exactly how.

## Screenshots

| debugging | theme editor |
|---|---|
| ![Debugging](docs/images/debugging.png) | ![Themes](docs/images/themes.png) |
| **start window** | **new project** |
| ![Start window](docs/images/start-window.png) | ![New project](docs/images/new-project.png) |
| **light** | **blue** |
| ![Light](docs/images/main-light.png) | ![Blue](docs/images/main-blue.png) |

## Development

```sh
cmake --preset debug && cmake --build --preset debug
ctest --preset release          # unit, GCC/GDB integration and performance tests
python3 scripts/benchmark.py    # the performance table above
scripts/screenshots.sh          # regenerate docs/images
```

More in [docs/BUILDING.md](docs/BUILDING.md) and [CONTRIBUTING.md](CONTRIBUTING.md).

## Roadmap

- [x] solutions, projects and open folder
- [x] incremental, parallel GCC builds
- [x] GDB debugging: breakpoints, stepping, Autos, Locals, Watch, Call Stack
- [x] live error squiggles
- [x] Quick Run for single files
- [x] themes and a theme editor
- [ ] semantic IntelliSense through clangd
- [ ] CMake projects
- [ ] a Git Changes window
- [x] installs in one line and updates itself
- [ ] prebuilt releases

## Not Microsoft

This is an independent project. It isn't made, endorsed or supported by
Microsoft. "Visual Studio" is a Microsoft trademark. Every icon and image in
here is original.

## License

[MIT](LICENSE)
