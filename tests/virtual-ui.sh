#!/usr/bin/env bash
# Synthetic pixels only. Never use the caller's display or capture to disk.
set -euo pipefail
cd "$(dirname "$0")/.."
umask 077
[[ -x build/virtual-vox && ! -L build ]]
tmp=$(mktemp -d build/virtual-ui.XXXXXXXX)
cleanup() {
  if [[ -n ${app:-} ]]; then kill "$app" 2>/dev/null || true; fi
  if [[ -n ${server:-} ]]; then kill "$server" 2>/dev/null || true; fi
  rm -f "$tmp/display" "$tmp/log"
  rmdir "$tmp"
}
trap cleanup EXIT
unset DISPLAY WAYLAND_DISPLAY
export SDL_VIDEODRIVER=x11 SDL_AUDIODRIVER=dummy
Xvfb -screen 0 960x620x24 -nolisten tcp -displayfd 3 3>"$tmp/display" >"$tmp/log" 2>&1 & server=$!
for i in {1..80}; do [[ -s $tmp/display ]] && break; sleep .05; done
display=$(cat "$tmp/display")
[[ $display =~ ^[0-9]+$ ]]
export DISPLAY=:$display
build/virtual-display
build/virtual-vox & app=$!
for i in {1..80}; do
    xdotool mousemove 250 250
    w=$(xdotool getmouselocation --shell | sed -n 's/^WINDOW=//p')
    if [[ $(xdotool getwindowname "$w" 2>/dev/null) == "Virtual Vox | Ready"* ]]; then break; fi
    sleep .05
done
check() {
    for i in {1..120}; do
        if [[ $(xdotool getwindowname "$w") == "Virtual Vox | $1"* ]]; then
            sleep .06
            return
        fi
        sleep .05
    done
    echo "Missing simulated state: $1" >&2
    exit 1
}
key() { xdotool key --delay 55 "$@"; }
pixels() {
    magick import -window "$w" -crop "$1" +repage -format '%#' info:
}
eyes() { pixels 280x130+70+165; }
answer() { pixels 400x44+440+250; }
check Ready
xdotool windowfocus "$w"
idle=$(eyes)
key Return; check Listening
listen=$(eyes)
check 'Processing | Draft'
thinking=$(eyes)
draft=$(answer)
check 'Speaking | Final'
spoken=$(eyes)
final=$(answer)
check 'Complete | Final'
[[ -n $idle && $idle != "$listen" && $listen != "$thinking" && $thinking != "$spoken" ]]
[[ -n $draft && $draft != "$final" && $(answer) == "$final" ]]
for action in x r; do
    key Return; check 'Speaking | Final'
    key "$action"; check 'Stopped | Final'
    [[ $(answer) == "$final" ]]
done
key Return; check 'Processing | Draft'; key r; check 'Stopped | Final'
[[ $(answer) == "$final" ]]
key Tab p 2 Return; check Listening; check 'Headphones | Final'
english=$(answer)
[[ $english != "$final" ]]
key 9; check 'Stopped | Final'; key 9 Return; check Listening
check 'Processing | Draft'; check 'Complete | Final'
[[ $(answer) == "$english" ]]
key p 1 Return; check Listening; key m; check Muted; key Return; check Muted
key m; check Stopped
# The main flow must also work without memorizing shortcuts.
click() { xdotool mousemove --window "$w" "$1" "$2" click 1; sleep .08; }
click 733 110
click 113 516; check Listening; check 'Speaking | Final'
[[ $(answer) == "$final" ]]
click 298 512; check 'Stopped | Final'
click 418 512; check Muted
click 113 516; check Muted
click 418 512; check Stopped
click 805 106
click 580 514
click 580 376
click 113 516; check Listening; check 'Headphones | Final'
[[ $(answer) == "$english" ]]
click 622 451; check 'Stopped | Final'
offline=$(pixels 414x24+434+405)
click 622 451
held=$(pixels 414x24+434+405)
[[ $held != "$offline" ]]
click 113 516; check Listening; check 'Complete | Final'
[[ $(pixels 414x24+434+405) == "$held" ]]
click 580 376
click 113 516; check 'Headphones | Final'
click 773 513; check 'Stopped | Final'
key Escape; wait "$app"; unset app
echo 'PASS: private display, synthetic eyes, draft/final pixels, Stop, recovery, loss and mute'
