# Changelog

All notable changes to this project are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses
[Semantic Versioning](https://semver.org/).

## [17.0.0] - 2026-12-04

First public release.

### Added
- VS 2022–style shell: custom title bar with integrated menus, feature search
  (`Ctrl+Q`), Standard and Debug toolbars, dockable tool windows with separate
  design and debug layouts, and a coloured status bar (no solution / solution /
  debugging).
- Start window, Create a new project (5 templates), Add New Item, Clone
  repository.
- Solutions (`.nsln`) and projects (`.nproj`), Open Folder mode, Project
  Property Pages (General, C/C++, Linker, Debugging).
- Code editor with highlighting, folding, structure guides, completion, find and
  replace, bookmarks, a navigation bar, and live GCC squiggles.
- Incremental parallel GCC build with header dependency tracking.
- GDB debugger: breakpoints, stepping, Run To Cursor, Locals, Watch, Call Stack,
  Breakpoints window, data tips.
- Output, Error List, Task List, Find Results, Properties and Terminal windows.
- Themes: Dark, Light, Blue, Midnight Purple, High Contrast, and a theme editor
  with live preview and import/export.
- Unit tests plus GCC/GDB integration tests, and GitHub Actions CI.
