#!/usr/bin/env bash
set -euo pipefail
umask 077
ulimit -c 0
cd "$(dirname "$0")/.."
[[ $EUID != 0 && ! -L build && -x build/vox-talk-check &&
   -f ${VOX_WHISPER_MODEL:-} && -f ${VOX_RELAY_ROOT:-}/speech/session.sh ]] ||
    { echo 'Build talk-check and set the trusted model and Relay checkout.' >&2; exit 2; }
exec env -i PATH="$PATH" LANG=C.UTF-8 VOX_RELAY_ROOT="$VOX_RELAY_ROOT" \
    VOX_WHISPER_MODEL="$VOX_WHISPER_MODEL" \
    python3 -IB tests/private_x.py talk 1100x760 "$@" </dev/null
