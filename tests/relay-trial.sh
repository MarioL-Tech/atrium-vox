#!/usr/bin/env bash
# One existing disposable offline harness. Never fall back to host networking.
set -euo pipefail
umask 077
ulimit -c 0
unset DISPLAY WAYLAND_SOCKET WAYLAND_DISPLAY XAUTHORITY
cd "$(dirname "$0")/.."
[[ $EUID != 0 && ( $# == 1 || ( $# == 2 && ( $2 == --stop-draft || $2 == --lose-final ) ) ) &&
   $1 == /* && -x "$1/target/debug/atrium-relay" ]] ||
    { echo 'Usage: bash tests/relay-trial.sh /absolute/path/to/atrium-relay [--stop-draft|--lose-final]' >&2; exit 2; }
for tool in Xvfb xdotool magick unshare setpriv ip python3; do
    command -v "$tool" >/dev/null || { echo "Missing trial tool: $tool" >&2; exit 2; }
done
[[ ! -L build && -x build/virtual-trial ]] ||
    { echo 'Build the trial first: bash build.sh virtual-trial' >&2; exit 2; }
scratch=$(mktemp -d "$PWD/build/trial.XXXXXXXX")
trap 'rm -rf -- "$scratch"' EXIT
mkdir "$scratch"/{home,tmp,runtime}
env -i HOME="$scratch/home" TMPDIR="$scratch/tmp" XDG_RUNTIME_DIR="$scratch/runtime" \
    PATH="$PATH" LANG=C.UTF-8 ATRIUM_DEMO_WORKER=fake \
    unshare --user --map-current-user --net --keep-caps bash -ec '
        ip link set lo up
        exec setpriv --inh-caps=-all --ambient-caps=-all -- python3 -IB tests/relay-trial.py "$@"
    ' trial "$@" </dev/null
