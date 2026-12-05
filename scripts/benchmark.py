#!/usr/bin/env python3
"""Measure Visual Studio Linux's performance and print a Markdown report.

    scripts/benchmark.py [build-dir]        (default: build/release)

It reports:
  * process startup to first rendered frame (main window with the demo
    solution, and the start window), the median of several runs
  * peak memory (max RSS) with the demo solution open
  * the size of the executable
  * the micro-benchmarks from tests/tst_perf (lexer, highlighter, editor,
    keystroke latency, parsers, theme switch)

Runs headless (QT_QPA_PLATFORM=offscreen) with a throw-away settings
directory, so your own configuration is never touched.
"""
import json
import os
import platform
import resource
import statistics
import subprocess
import sys
import tempfile
import time
from pathlib import Path

root = Path(__file__).resolve().parent.parent
build = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else root / "build" / "release"
app = build / "src" / "vslinux"
perf = build / "tests" / "tst_perf"
demo = root / "examples" / "Demo" / "Demo.nsln"
RUNS = 15

if not app.exists():
    sys.exit(f"{app} not found: build first (cmake --build --preset release)")

tmp = tempfile.TemporaryDirectory()
env = dict(os.environ, QT_QPA_PLATFORM="offscreen",
           XDG_CONFIG_HOME=f"{tmp.name}/config", XDG_DATA_HOME=f"{tmp.name}/data",
           XDG_CACHE_HOME=f"{tmp.name}/cache")
shot = f"{tmp.name}/shot.png"


def run(args):
    t = time.perf_counter()
    subprocess.run([str(app), "--screenshot", shot, *args], env=env, check=True,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return (time.perf_counter() - t) * 1000


def median_ms(args):
    run(args)  # warm the page cache
    return statistics.median(run(args) for _ in range(RUNS))


# --screenshot-delay 0 grabs the window on the first event-loop iteration
# after show(), then exits: process start -> first frame -> exit.
main_ms = median_ms(["--screenshot-delay", "0", str(demo)])
start_ms = median_ms(["--screenshot-of", "start", "--screenshot-delay", "0"])

# Peak RSS with the demo open and idle for 3 s (live analysis has run).
before = resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss
subprocess.run([str(app), "--screenshot", shot, "--screenshot-delay", "3000", str(demo)],
               env=env, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
rss_mb = resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss / 1024

size_mb = app.stat().st_size / 1e6

micro = {}
if perf.exists():
    out = f"{tmp.name}/perf.json"
    subprocess.run([str(perf)], env=dict(env, VSL_PERF_OUT=out), check=True,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    micro = json.loads(Path(out).read_text())

for d in (root / "examples" / "Demo" / "bin", root / "examples" / "Demo" / "Demo" / "obj"):
    subprocess.run(["rm", "-rf", str(d)])

cpu = "unknown CPU"
try:
    for line in Path("/proc/cpuinfo").read_text().splitlines():
        if line.startswith("model name"):
            cpu = line.split(":", 1)[1].strip()
            break
except OSError:
    pass
gcc = subprocess.run(["g++", "--version"], capture_output=True, text=True).stdout.splitlines()[0]

labels = {
    "lexer_mb_per_s": "C++ lexer throughput",
    "lexer_lines_per_s": "C++ lexer, lines",
    "highlight_20k_lines_ms": "Highlight a 20,000-line file",
    "editor_open_20k_lines_ms": "Open a 20,000-line file in the editor (incl. first paint)",
    "keystroke_latency_ms": "Keystroke in a 20,000-line file (edit + re-highlight + repaint)",
    "diagnostics_lines_per_s": "GCC diagnostic parsing",
    "gdbmi_records_per_s": "GDB/MI record parsing",
    "main_window_first_paint_ms": "Construct and paint the main window (in-process)",
    "theme_switch_ms": "Switch theme (restyle + repaint the whole IDE)",
}

print(f"Measured on {cpu}, {platform.system()} {platform.release()}, {gcc}, "
      f"Release build (-O3, LTO), offscreen platform.\n")
print("| Metric | Result |\n|---|---|")
print(f"| Startup to first frame, main window + demo solution (median of {RUNS}) | {main_ms:.0f} ms |")
print(f"| Startup to first frame, start window (median of {RUNS}) | {start_ms:.0f} ms |")
print(f"| Peak memory (max RSS), demo solution open | {rss_mb:.0f} MB |")
print(f"| Executable size | {size_mb:.1f} MB |")
for key, label in labels.items():
    if key in micro:
        v = micro[key]
        print(f"| {label} | {v['value']:.2f} {v['unit']} |")
