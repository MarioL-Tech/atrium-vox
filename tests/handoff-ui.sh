#!/usr/bin/env bash
# Build only, or run the guarded synthetic display checks. No desktop launch.
set -euo pipefail
unset CDPATH DISPLAY WAYLAND_DISPLAY WAYLAND_SOCKET XAUTHORITY
cd "$(dirname "$0")/.."
[[ $# == 1 && ( $1 == --build-only || $1 == --check ) && ! -L build ]] ||
    { echo 'Usage: bash tests/handoff-ui.sh --build-only | --check' >&2; exit 2; }
umask 077
ulimit -c 0
mkdir -p build
pkg-config --exists sdl2 SDL2_ttf || { echo 'Need SDL2 and SDL2_ttf development packages.' >&2; exit 1; }
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -pedantic -O2 tests/handoff_display.cpp \
    $(pkg-config --cflags --libs sdl2 SDL2_ttf) -o build/virtual-handoff
if [[ $1 == --check ]]; then
    before=$(stat -Lc %i /proc/self/ns/pid)
    exec env -i PATH="$PATH" LANG=C.UTF-8 unshare --user --map-current-user --pid --fork \
        --mount-proc --kill-child -- python3 -IB tests/private_x_check.py --handoff "$before" </dev/null
fi
