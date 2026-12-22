#!/usr/bin/env bash
set -euo pipefail
umask 077
ulimit -c 0
cd "$(dirname "$0")"
if [[ $# != 1 || ( $1 != --offline && $1 != --chatgpt ) ]]; then
    echo 'Usage: bash talk.sh --offline | --chatgpt'
    echo 'Requires VOX_RELAY_ROOT, VOX_WHISPER_MODEL and bash build.sh talk.'
    exit 2
fi
[[ -x build/vox-talk && -f ${VOX_WHISPER_MODEL:-} && -f ${VOX_RELAY_ROOT:-}/speech/session.sh ]] ||
    { echo 'Check VOX_RELAY_ROOT, VOX_WHISPER_MODEL and bash build.sh talk.' >&2; exit 2; }
if [[ $1 == --chatgpt ]]; then
    [[ -t 0 && -t 1 ]] || { echo 'Use a private foreground terminal.' >&2; exit 2; }
    echo 'ChatGPT: eligible final text and session context go to OpenAI. Audio stays local.'
fi
exec python3 -IB sim/talk_launch.py "$1"
