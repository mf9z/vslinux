# Performance

Visual Studio Linux is meant to feel instant: native C++20 compiled with `-O3` and
link-time optimisation, Qt Widgets (no web runtime), and no blocking work on
the UI thread.

## Results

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

## How it is measured

`scripts/benchmark.py [build-dir]` produces the table above. It runs headless
(`QT_QPA_PLATFORM=offscreen`) with a throw-away settings directory.

- **Startup to first frame** runs the real executable with
  `--screenshot <file> --screenshot-delay 0`. This constructs the IDE, opens
  the demo solution, shows the window, renders the first frame on the first
  event-loop iteration, saves it and exits. The number is the median wall-clock
  time of 15 runs after one warm-up run (warm page cache, which is how an IDE
  is usually started).
- **Peak memory** is the max RSS of a run that keeps the demo solution open
  for 3 seconds, so live analysis has already run.
- **Micro-benchmarks** come from [`tests/tst_perf.cpp`](../tests/tst_perf.cpp).
  It also runs in `ctest`, with thresholds about 10x looser than the numbers
  here, so a gross regression fails CI:
  - *lexer*: 200,000 lines of varied C++ (templates, raw strings, lambdas,
    preprocessor), best of 5.
  - *highlight*: a 20,000-line `QTextDocument` with the syntax highlighter
    attached.
  - *open in editor*: `setPlainText` of 20,000 lines into the real
    `CodeEditor`, plus the first full paint with all margins.
  - *keystroke*: 200 key presses in the middle of a 20,000-line file, each
    followed by a full repaint of the editor. The figure is per key.
  - *parsers*: 100,000 GCC diagnostic lines and 100,000 GDB/MI stack/locals
    records.
  - *main window*: construct the complete IDE window with every menu, toolbar
    and tool window, show it, and paint it.
  - *theme switch*: switch the live main window through all built-in themes,
    restyling and repainting it each time.

Run them yourself:

```bash
cmake --build --preset release
python3 scripts/benchmark.py
```

## Where the speed comes from

- **Build flags**: Release uses `-O3` with LTO. `QT_USE_QSTRINGBUILDER` fuses
  string concatenations, and `QT_NO_FOREACH` rules out accidental container
  copies.
- **Lexer**: hand-written, works on `QStringView` with no regexes and no
  per-token allocations. Keywords, control words and known types are looked
  up by hashing the `QStringView` into static sets, so no temporary strings
  are made. Removing the old per-identifier `QString` copies took the lexer
  from 314 to 502 MB/s. Multi-line state (comments, raw strings) is carried per block, so
  `QSyntaxHighlighter` re-lexes only the edited line unless its end state
  changes.
- **Editor painting**: margins draw only the visible blocks. Icons are
  rendered once per colour and size and then cached.
- **Off the UI thread**: builds, live `-fsyntax-only` analysis, GDB and the
  terminal are separate processes read asynchronously. Find in Files and the
  Task List scan use `QtConcurrent`. Live analysis is debounced, and a newer
  request kills the running one.
- **Incremental builds**: object files are reused when the source, every
  header it includes (from GCC's `-MMD` dependency files) and the full command
  line are unchanged. Translation units compile in parallel, one process per
  core.
- **Theme switch**: one generated style sheet, applied once; widgets restyle
  in place with no restart.
