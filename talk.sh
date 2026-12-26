#!/usr/bin/env bash
set -euo pipefail
umask 077
ulimit -c 0
if [[ $# != 1 || ( $1 != --offline && $1 != --chatgpt &&
                    $1 != --conversation-offline && $1 != --conversation-chatgpt &&
                    $1 != --check-conversation ) ]]; then
    printf '%s\n' \
        'Virtual Vox · choose one mode. Nothing started.' \
        'First run: bash talk.sh --check-conversation   (private setup check, no audio)' \
        'Open conversation after setup:' \
        '  bash talk.sh --conversation-offline   Local recognition, test replies' \
        '  bash talk.sh --conversation-chatgpt   Live OpenAI replies, separate authorization' \
        'Both use the real microphone only after N then Enter. X stops.' \
        'Earlier narrow modes: --offline or --chatgpt. See docs/talk.md.'
    exit 2
fi

# Check only the supplied locations and required commands. Report the full
# setup list before invoking Python, fontconfig, the desktop or Relay.
unset CDPATH
if [[ $0 == */* ]]; then
    cd -- "${0%/*}/" 2>/dev/null || { echo 'Open the Vox checkout and run bash talk.sh there.' >&2; exit 2; }
fi
missing=()
[[ -f sim/talk_launch.py && -r sim/talk_launch.py ]] ||
    missing+=('Use the complete Vox checkout containing sim/talk_launch.py.')
[[ -f build/vox-talk && -x build/vox-talk ]] ||
    missing+=('Build the desktop in the talk development shell: bash build.sh talk')
[[ -f ${VOX_WHISPER_MODEL:-} && -r ${VOX_WHISPER_MODEL:-} ]] ||
    missing+=('Choose a readable multilingual model: export VOX_WHISPER_MODEL=/path/to/ggml-small.bin')
if [[ ! -d ${VOX_RELAY_ROOT:-} ]]; then
    missing+=('Choose the trusted Relay checkout: export VOX_RELAY_ROOT=/path/to/atrium-relay')
else
    [[ -f $VOX_RELAY_ROOT/speech/session.sh && -r $VOX_RELAY_ROOT/speech/session.sh ]] ||
        missing+=('Set VOX_RELAY_ROOT to a matching checkout with readable speech/session.sh.')
    [[ -f $VOX_RELAY_ROOT/target/debug/atrium-relay && -x $VOX_RELAY_ROOT/target/debug/atrium-relay ]] ||
        missing+=('Build the debug binary in that Relay checkout: cargo build --locked')
fi
command -v python3 >/dev/null || missing+=('Use a shell with Python 3 (python3).')
command -v fc-match >/dev/null || missing+=('Use a shell with fontconfig (fc-match) and a sans font.')
[[ $1 == --check-conversation || -n ${WAYLAND_DISPLAY:-} || -n ${DISPLAY:-} ]] ||
    missing+=('No video display. Start Vox from your graphical session.')
if [[ $1 == --chatgpt || $1 == --conversation-chatgpt ]]; then
    [[ -t 0 && -t 1 ]] || missing+=('Use a private foreground terminal for live authorization.')
fi
if (( ${#missing[@]} )); then
    {
        echo 'Setup incomplete. Nothing started. Replace any example paths with your own.'
        printf '  - %s\n' "${missing[@]}"
        echo 'Next: fix the items above, then run bash talk.sh --check-conversation'
        echo 'See docs/talk.md for the talk shell and first-run steps.'
    } >&2
    exit 2
fi
if [[ $1 == --conversation-* ]]; then
    echo 'Open conversation: one session, no wake word. Use alone. Nearby speech or TV may be transcribed and shared.'
    echo 'The real microphone stays off until consent and Begin. Output starts as text only.'
    echo 'Tab: DE/EN. N: consent. Enter: Begin. Wait for Listening. X: Stop. No spoken approvals.'
fi
if [[ $1 == --chatgpt || $1 == --conversation-chatgpt ]]; then
    echo 'ChatGPT: eligible final text and session context go to OpenAI. Audio stays local.'
fi
exec python3 -IB sim/talk_launch.py "$1"
