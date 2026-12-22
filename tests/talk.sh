#!/usr/bin/env bash
set -euo pipefail
umask 077
ulimit -c 0
cd "$(dirname "$0")/.."
[[ $EUID != 0 && ! -L build && -x build/vox-talk-check &&
   -f ${VOX_WHISPER_MODEL:-} && -f ${VOX_RELAY_ROOT:-}/speech/session.sh ]] ||
    { echo 'Build talk-check and set the trusted model and Relay checkout.' >&2; exit 2; }
tmp=$(mktemp -d "$PWD/build/talk.XXXXXXXX")
trap 'rm -rf -- "$tmp"' EXIT
mkdir "$tmp"/{home,tmp,runtime}
env -i HOME="$tmp/home" TMPDIR="$tmp/tmp" XDG_RUNTIME_DIR="$tmp/runtime" \
    PATH="$PATH" LANG=C.UTF-8 VOX_RELAY_ROOT="$VOX_RELAY_ROOT" VOX_WHISPER_MODEL="$VOX_WHISPER_MODEL" \
    unshare --user --map-current-user --net --keep-caps bash -ec '
        ip link set lo up
        exec setpriv --inh-caps=-all --ambient-caps=-all -- python3 -IB tests/talk.py "$@"
    ' test "$@" </dev/null
