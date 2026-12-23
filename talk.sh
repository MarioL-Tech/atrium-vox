#!/usr/bin/env bash
set -euo pipefail
umask 077
ulimit -c 0
cd "$(dirname "$0")"
if [[ $# != 1 || ( $1 != --offline && $1 != --chatgpt &&
                    $1 != --conversation-offline && $1 != --conversation-chatgpt &&
                    $1 != --check-conversation ) ]]; then
    echo 'Usage: bash talk.sh --check-conversation | --conversation-offline | --conversation-chatgpt | --offline | --chatgpt'
    echo 'Requires VOX_RELAY_ROOT, VOX_WHISPER_MODEL and bash build.sh talk.'
    exit 2
fi
[[ -x build/vox-talk ]] || { echo 'Build the desktop first: bash build.sh talk' >&2; exit 2; }
[[ -f ${VOX_WHISPER_MODEL:-} && -r ${VOX_WHISPER_MODEL:-} ]] ||
    { echo 'Set VOX_WHISPER_MODEL to a readable local multilingual model file.' >&2; exit 2; }
[[ -n ${VOX_RELAY_ROOT:-} && -f $VOX_RELAY_ROOT/speech/session.sh ]] ||
    { echo 'Set VOX_RELAY_ROOT to the Relay checkout containing speech/session.sh.' >&2; exit 2; }
[[ -x $VOX_RELAY_ROOT/target/debug/atrium-relay ]] ||
    { echo 'Build the matching offline Relay debug binary before starting Vox.' >&2; exit 2; }
command -v python3 >/dev/null || { echo 'Python 3 is required for the local launcher.' >&2; exit 2; }
[[ $1 == --check-conversation || -n ${WAYLAND_DISPLAY:-} || -n ${DISPLAY:-} ]] ||
    { echo 'No video display. Start Vox from your graphical session.' >&2; exit 2; }
if [[ $1 == --conversation-* ]]; then
    echo 'Open conversation: use alone. Nearby speech or TV may be transcribed and shared.'
    echo 'One session, no wake word. Mic off until consent and Begin. X stops. No spoken approvals.'
fi
if [[ $1 == --chatgpt || $1 == --conversation-chatgpt ]]; then
    [[ -t 0 && -t 1 ]] || { echo 'Use a private foreground terminal.' >&2; exit 2; }
    echo 'ChatGPT: eligible final text and session context go to OpenAI. Audio stays local.'
fi
exec python3 -IB sim/talk_launch.py "$1"
