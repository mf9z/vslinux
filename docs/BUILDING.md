# Building Visual Studio Linux

## Requirements

| | Minimum | Notes |
|---|---|---|
| GCC | 11 | C++20. Clang works but is untested. |
| CMake | 3.21 | |
| Ninja | any | Make also works. |
| Qt | 6.4 | Widgets, Gui, Svg, Concurrent; Test for the tests. |
| GDB | 12 | Needed at runtime for debugging. |

Install packages with the commands in the [README](../README.md#building).

## Presets

```bash
cmake --preset release && cmake --build --preset release   # -O3, LTO
cmake --preset debug   && cmake --build --preset debug     # -g, no LTO
ctest --preset release
```

The binary is `build/<preset>/src/vslinux`.

## Options

| Option | Default | Effect |
|---|---|---|
| `VSL_BUILD_TESTS` | `ON` | Build the QtTest suites in `tests/`. |
| `VSL_ENABLE_LTO` | `ON` | Link-time optimisation for Release builds (when the toolchain supports it). |
| `VSL_UPDATER` | `OFF` | Build the self-updater. `scripts/install.sh` turns it on; it updates the git checkout the build came from, rebuilds and reinstalls. |
| `VSL_NATIVE` | `OFF` | Add `-march=native`. Use it for a personal build, not for packages. |

## Tests

`ctest` runs all suites with `QT_QPA_PLATFORM=offscreen` and throwaway
`XDG_*` directories, so they never touch your settings:

| Suite | Covers |
|---|---|
| `tst_cpplexer` | Tokenizer: keywords, literals, raw strings, comments, preprocessor. |
| `tst_diagnosticparser` | Parsing GCC/ld output into Error List entries. |
| `tst_gdbmiparser` | GDB/MI records and values. |
| `tst_theme` | Every built-in theme resolves every role; the QSS has no leftover placeholders. |
| `tst_solution` | Loading and saving `.nsln` / `.nproj`, filters, configurations. |
| `tst_breakpoints` | Breakpoint store and line tracking. |
| `tst_buildmanager` | Real GCC builds: incremental, header changes, errors, flag changes, clean. |
| `tst_debugger` | Real GDB session: breakpoints, locals, evaluate, stepping, exit code. |
| `tst_quickrun` | Quick Run end to end: a lone hello-world `main.cpp` is built and run; compile errors stop the run. |
| `tst_updater` | The self-updater against a local git remote: up to date, new commits fetched and built, auto-install, a failing build. |
| `tst_perf` | Performance benchmarks with regression thresholds (see [PERFORMANCE.md](PERFORMANCE.md)). |

## Screenshots

`scripts/screenshots.sh [build-dir]` regenerates `docs/images/*.png` by running
Visual Studio Linux headlessly (`--screenshot`, `--screenshot-of`, `--theme`,
`--screenshot-debug-at`) with a temporary config directory.

## Installing and packaging

```bash
cmake --preset release -DCMAKE_INSTALL_PREFIX=/usr
cmake --build --preset release
sudo cmake --install build/release
```

This installs the binary, `vslinux.desktop`, and the scalable icon. An Arch
`PKGBUILD` is in `packaging/arch/`.
