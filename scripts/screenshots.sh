#!/usr/bin/env bash
# Regenerates the screenshots in docs/images using the app's headless
# --screenshot mode. Uses a throw-away settings directory so your own
# configuration is never touched.
#
#   scripts/screenshots.sh [path/to/vslinux]
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
bin="${1:-$root/build/release/src/vslinux}"
out="$root/docs/images"
demo="$root/examples/Demo"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

export QT_QPA_PLATFORM=offscreen
export XDG_CONFIG_HOME="$tmp/config" XDG_DATA_HOME="$tmp/data" XDG_CACHE_HOME="$tmp/cache"
mkdir -p "$out"

shot() { "$bin" --screenshot "$out/$1.png" "${@:2}"; echo "  $1.png"; }

echo "Writing screenshots to $out"
shot main-dark   "$demo/Demo.nsln"
shot main-light  --theme Light "$demo/Demo.nsln"
shot main-blue   --theme Blue "$demo/Demo.nsln"
shot debugging   --screenshot-delay 7000 --screenshot-debug-at "$demo/Demo/main.cpp:15" "$demo/Demo.nsln"
mkdir -p "$tmp/hello"
printf '#include <iostream>\n\nint main()\n{\n    std::cout << "Hello World!" << std::endl;\n    return 0;\n}\n' > "$tmp/hello/main.cpp"
shot quick-run   --screenshot-delay 3000 --screenshot-quick-run "$tmp/hello/main.cpp"
shot start-window --screenshot-of start --screenshot-delay 1200
shot new-project  --screenshot-of newproject --screenshot-delay 1200
shot themes       --screenshot-of themes --screenshot-delay 1200
rm -rf "$demo/bin" "$demo/Demo/obj"
