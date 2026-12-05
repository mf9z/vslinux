#!/usr/bin/env bash
# Installs Visual Studio Linux for the current user, with automatic updates.
#
#   curl -fsSL https://raw.githubusercontent.com/mf9z/vslinux/main/scripts/install.sh | bash
#
# It keeps a clone of the repository in ~/.local/share/vslinux/src, builds it
# there and installs to ~/.local (the app menu entry included). The app then
# updates itself from that clone: when GitHub has new commits it pulls,
# rebuilds and reinstalls in the background, and asks you to restart.
# Running this script again also updates. No sudo needed.
#
#   VSL_PREFIX=/opt/vslinux  install somewhere else (must be writable)
#   VSL_REPO=<git url>       install from a fork
set -euo pipefail

repo="${VSL_REPO:-https://github.com/mf9z/vslinux.git}"
branch="${VSL_BRANCH:-main}"
home="${XDG_DATA_HOME:-$HOME/.local/share}/vslinux"
prefix="${VSL_PREFIX:-$HOME/.local}"

say() { printf '\033[1;35m==>\033[0m %s\n' "$*"; }
die() { printf '\033[1;31merror:\033[0m %s\n' "$*" >&2; exit 1; }

missing=()
for tool in git g++ cmake ninja; do
    command -v "$tool" >/dev/null 2>&1 || missing+=("$tool")
done
if ((${#missing[@]})); then
    echo "Missing: ${missing[*]}. Install the build tools and Qt 6 first:" >&2
    echo "  Arch:          sudo pacman -S --needed base-devel git cmake ninja qt6-base qt6-svg gdb" >&2
    echo "  Debian/Ubuntu: sudo apt install build-essential git cmake ninja-build qt6-base-dev libqt6svg6-dev libgl1-mesa-dev gdb" >&2
    echo "  Fedora:        sudo dnf install gcc-c++ git cmake ninja-build qt6-qtbase-devel qt6-qtsvg-devel gdb" >&2
    exit 1
fi
command -v gdb >/dev/null 2>&1 || echo "note: gdb is not installed; everything but debugging will work." >&2

mkdir -p "$home"
if [ -d "$home/src/.git" ]; then
    say "Updating $home/src"
    git -C "$home/src" fetch --quiet origin "$branch"
    git -C "$home/src" merge --ff-only --quiet "origin/$branch" || die "$home/src has local changes; fix or delete it and run this again."
else
    say "Cloning $repo"
    git clone --quiet --branch "$branch" "$repo" "$home/src"
fi

say "Building (this takes a minute or two)"
cmake -S "$home/src" -B "$home/build" -G Ninja --log-level=WARNING \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="$prefix" \
    -DVSL_UPDATER=ON \
    -DVSL_BUILD_TESTS=OFF >/dev/null || die "configure failed (is Qt 6 installed? see the list above)"
cmake --build "$home/build"

say "Installing to $prefix"
bin="$prefix/bin/vslinux"
# A running copy can't be overwritten in place, but it can be moved aside.
[ -e "$bin" ] && mv -f "$bin" "$bin.old"
cmake --install "$home/build" >/dev/null
rm -f "$bin.old"

# Refresh the app menu.
command -v update-desktop-database >/dev/null 2>&1 && update-desktop-database -q "$prefix/share/applications" 2>/dev/null || true
command -v kbuildsycoca6 >/dev/null 2>&1 && kbuildsycoca6 >/dev/null 2>&1 || true
command -v gtk-update-icon-cache >/dev/null 2>&1 && gtk-update-icon-cache -q -t "$prefix/share/icons/hicolor" 2>/dev/null || true

say "Done. Open Visual Studio Linux from your app menu, or run: $bin"
case ":$PATH:" in
    *":$prefix/bin:"*) ;;
    *) echo "      ($prefix/bin is not on your PATH; add it to run 'vslinux' from a terminal)" ;;
esac
