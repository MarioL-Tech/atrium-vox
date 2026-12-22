#!/usr/bin/env bash
# Synthetic pixels only. Never use the caller's display or capture to disk.
set -euo pipefail
unset DISPLAY WAYLAND_DISPLAY WAYLAND_SOCKET app server
walks=(default guided silence context once navigation resize minimum compact tiny activation clear recovery reconnect)
usage() {
    echo 'Usage: bash tests/virtual-ui.sh [--small] [walkthrough|all]'
    echo "Walkthroughs: ${walks[*]}"
    echo 'all runs each walkthrough in order, stopping on failure.'
}
screen=960x620
scale=80
size=()
case ${1:-} in
    --help|-h) usage; exit 0 ;;
    --small) screen=800x480; scale=64; size=(--small); shift ;;
    "") if (( $# )); then shift; fi ;; # older empty size argument
esac
walk=${1:-default}
(( $# <= 1 )) || { usage >&2; exit 2; }
if [[ $walk == all ]]; then
    for entry in "${walks[@]}"; do
        echo "Private walkthrough: ${size[*]} $entry"
        bash "$0" "${size[@]}" "$entry"
    done
    exit 0
fi
valid=false
for entry in "${walks[@]}"; do
    if [[ $entry == "$walk" ]]; then valid=true; break; fi
done
[[ $valid == true ]] || { usage >&2; exit 2; }
initial=Ready
case $walk in
    compact)
        if (( scale == 80 )); then screen=560x364; else screen=550x350; fi
        scale=50 ;;
    tiny)
        if (( scale == 80 )); then screen=549x350; else screen=550x349; fi
        initial='Enlarge window to 550 x 350' ;;
esac
for tool in Xvfb xdotool magick; do
    command -v "$tool" >/dev/null || { echo "Missing desktop test tool: $tool" >&2; exit 2; }
done
cd "$(dirname "$0")/.."
umask 077
[[ ! -L build && -x build/virtual-vox && -x build/virtual-display ]] ||
    { echo 'Build the demo first: bash build.sh virtual' >&2; exit 2; }
tmp=$(mktemp -d build/virtual-ui.XXXXXXXX)
cleanup() {
  if [[ -n ${app:-} ]]; then
    kill -CONT "$app" 2>/dev/null || true
    kill "$app" 2>/dev/null || true
  fi
  if [[ -n ${server:-} ]]; then
    kill "$server" 2>/dev/null || true
    wait "$server" 2>/dev/null || true
  fi
  rm -f "$tmp/display" "$tmp/log"
  rmdir "$tmp"
}
trap cleanup EXIT
export SDL_VIDEODRIVER=vox-unavailable SDL_AUDIODRIVER=dummy
guide=$(build/virtual-vox --help)
[[ $guide == "Virtual Vox: offline simulation."* && $(build/virtual-vox -h) == "$guide" ]]
[[ $guide == *"Guided pair"*"Silence"*"one submission"*"without replay"* ]]
if diagnostic=$(build/virtual-vox fictional-argument 2>&1); then exit 1; else [[ $? == 2 ]]; fi
[[ $diagnostic == 'Usage: virtual-vox [--help]' ]]
if diagnostic=$(build/virtual-vox 2>&1); then exit 1; else [[ $? == 1 ]]; fi
[[ $diagnostic == 'Virtual Vox: no SDL video display.'* && $diagnostic != *vox-unavailable* ]]
if diagnostic=$(build/virtual-display 2>&1); then exit 1; else [[ $? == 1 ]]; fi
[[ $diagnostic == 'Virtual Vox pixel check: video unavailable. Check SDL2 dummy video support.' ]]
export SDL_VIDEODRIVER=x11 SDL_AUDIODRIVER=dummy
export XAUTHORITY="$PWD/$tmp/isolated"
Xvfb -screen 0 "${screen}x24" -nolisten tcp -displayfd 3 3>"$tmp/display" >"$tmp/log" 2>&1 & server=$!
for i in {1..80}; do [[ -s $tmp/display ]] && break; sleep .05; done
display=$(cat "$tmp/display")
[[ $display =~ ^[0-9]+$ ]] || { echo 'Private Xvfb display did not start' >&2; exit 1; }
export DISPLAY=:$display
build/virtual-display
build/virtual-vox 2>/dev/null & app=$!
# Bind only to this launch. Never keep using the root window if mapping
# or initial synthesis takes longer than expected.
w=
for i in {1..120}; do
    kill -0 "$app" 2>/dev/null || { echo "Desktop exited before $initial" >&2; exit 1; }
    for candidate in $(xdotool search --onlyvisible --pid "$app" 2>/dev/null || :); do
        if [[ $(xdotool getwindowname "$candidate" 2>/dev/null) == "Virtual Vox | $initial"* ]]; then
            w=$candidate
            break 2
        fi
    done
    sleep .05
done
[[ -n $w ]] || { echo "No visible $initial window for this launch" >&2; exit 1; }
report() {
    # Only report a known synthetic status, never arbitrary window text.
    local state=unknown title candidate stage reason receipt
    title=$(xdotool getwindowname "$w" 2>/dev/null || :)
    for candidate in Example Ready Unavailable Stopped Muted Listening Processing Speaking Headphones Complete Wait Silent; do
        if [[ $title == "Virtual Vox | $candidate | "* ]]; then state=$candidate; break; fi
    done
    case $title in
        'Virtual Vox | Enlarge window to 550 x 350') state=Enlarge ;;
        'Virtual Vox | Move face on screen') state=Move ;;
    esac
    for stage in Offline Pending Draft Recovering Final Saved; do
        if [[ $state != unknown && "$title | " == "Virtual Vox | $state | $stage | "* ]]; then
            state="$state / $stage"
            break
        fi
    done
    for reason in 'DISPLAY STALLED' 'FOCUS LOST' 'LOCAL QUEUE STOPPED' 'OUTPUT CHANGED' 'GRANT EXPIRED' 'WINDOW CHANGED' \
                  'SAMPLE FAILED' 'REPLY AUDIO FAILED' RECONNECTED UNMUTED; do
        # A settled reply appends the mock sink after the stop reason.
        if [[ $state != unknown && "$title | " == *" | $reason | "* ]]; then
            state="$state / $reason"
            break
        fi
    done
    if [[ $state == *' / Final'* ]]; then
        for receipt in 'MOCK VOX' 'MOCK HEADSET' 'NO AUDIO'; do
            if [[ "$title | " == *" | $receipt | "* ]]; then
                state="$state / $receipt"
                break
            fi
        done
    fi
    echo "$walk: $1 at line $2 (last: $state)" >&2
    if [[ $state == *'DISPLAY STALLED'* ]]; then
        echo 'The presentation watchdog fired. Run one walkthrough at a time on an idle host.' >&2
    fi
    exit 1
}
trap 'report "walkthrough check failed" "$LINENO"' ERR
check() {
    for i in {1..120}; do
        if [[ $(xdotool getwindowname "$w" 2>/dev/null) == "Virtual Vox | $1"* ]]; then
            sleep .06
            return
        fi
        sleep .05
    done
    report "Missing simulated state: $1" "${BASH_LINENO[0]}"
}
key() {
    # On the private Xvfb keymap, xdotool's symbolic F6 also presses
    # Alt. Send plain F6 (keycode 72) without relaxing the chord guard.
    if [[ $# == 1 && $1 == F6 ]]; then set -- 72; fi
    xdotool key --delay 55 "$@"
}
move() { xdotool mousemove --window "$w" "$(($1*scale/80))" "$(($2*scale/80))"; }
pixels() {
    local width height x y
    IFS=x+ read -r width height x y <<<"$1"
    local crop="$((width*scale/80))x$((height*scale/80))+$((x*scale/80))+$((y*scale/80))"
    magick import -window "$w" -crop "$crop" +repage -format '%#' info:
}
eyes() { pixels 280x130+70+165; }
answer() { pixels 400x44+440+250; }
if [[ $walk == tiny ]]; then
    xdotool windowfocus "$w"
    key Return; sleep .2; check "$initial"
    key Escape; wait "$app"; unset app
    echo 'PASS: undersized startup stays inactive and can exit'
    exit
fi
check Ready
xdotool getwindowgeometry --shell "$w" | awk -F= -v s="$scale" -v display="$screen" '
    {g[$1]=$2}
    END {split(display,d,"x"); exit !(g["WIDTH"]==11*s && g["HEIGHT"]==7*s &&
        g["X"]>=0 && g["Y"]>=0 && g["X"]+11*s<=d[1] && g["Y"]+7*s<=d[2])}'
xdotool windowfocus "$w"
click() { move "$1" "$2"; xdotool click 1; sleep .08; }
if [[ $walk == reconnect ]]; then
    footer() { pixels 766x16+30+543; }
    activeHint=$(answer)
    initialFooter=$(footer)
    click 786 335; check Ready
    silentHint=$(answer)
    [[ $activeHint != "$silentHint" ]]
    click 782 455; check Ready
    [[ $(answer) == "$activeHint" ]]
    click 610 335; click 116 515; check Listening
    move 475 374; sleep .1
    beforeSubmit=$(footer)
    [[ $beforeSubmit != "$initialFooter" ]]
    click 750 514; check 'Stopped | Offline | RECONNECTED'
    [[ $(answer) == "$silentHint" ]]
    click 116 515; check Listening; check 'Complete | Final | NO AUDIO'
    saved=$(answer)
    key shift+2; check Complete
    key Return; check Listening
    key Right Left Left; sleep .12
    [[ $(footer) == "$beforeSubmit" ]]
    check 'Processing | Draft'
    afterSubmit=$(footer)
    [[ $afterSubmit != "$beforeSubmit" && $afterSubmit != "$initialFooter" ]]
    key r; check 'Stopped | Final | RECONNECTED | NO AUDIO'
    [[ $(answer) == "$saved" ]]
    key F6; check Stopped
    key Return; check Listening; check 'Speaking | Final'
    move 475 374; sleep .1
    playing=$(footer)
    [[ $playing != "$afterSubmit" && $playing != "$initialFooter" ]]
    click 790 374; check 'Stopped | Final | OUTPUT CHANGED'
    [[ $(answer) == "$saved" ]]
    key q; check Ready
    key Return; check Listening
    ignored=$(footer)
    [[ $ignored != "$beforeSubmit" && $ignored != "$initialFooter" &&
       $ignored != "$playing" && $ignored != "$afterSubmit" ]]
    click 475 374; check 'Stopped | Offline | OUTPUT CHANGED'
    key Escape; wait "$app"; unset app
    echo 'PASS: reconnect before submission vs draft, one silent reply and explicit new turn'
    exit
fi
if [[ $walk == recovery ]]; then
    move 418 512; xdotool mousedown 1; sleep .1; key b; check Ready
    xdotool mouseup 1; check Muted
    move 418 512; xdotool mousedown 1; sleep .1; key b; check 'Example | Draft'
    xdotool mouseup 1; sleep .15; key b; check Muted
    key m; check Stopped; key s; check Ready
    click 790 335; move 418 335; sleep .12
    route=$(pixels 414x112+434+320)
    click 489 38
    for outcome in Recovered Interrupted Cancelled Failed; do
        check "Example | Draft | $outcome"
        preview=$(answer)
        click 654 428; check "Example | Recovering | $outcome"
        blank=$(answer); [[ $preview != "$blank" ]]
        click 654 428; check "Example | Saved | $outcome"
        result=$(answer); [[ $result != "$blank" && $result != "$preview" ]]
        click 644 360
    done
    click 651 510; check Ready
    [[ $(pixels 414x112+434+320) == "$route" ]]
    key Return; check Listening; key b; check Listening
    check 'Processing | Draft'; key b; check 'Complete | Final'
    saved=$(answer)
    key b; check 'Example | Draft'
    key 2 r Delete m; check 'Example | Draft'
    move 654 428; sleep .1
    clearHint=$(pixels 350x56+30+366)
    kill -STOP "$app"; xdotool mousedown 1; sleep .18; kill -CONT "$app"
    check 'Example | Draft | Recovered | DISPLAY STALLED'
    xdotool mouseup 1; sleep .15
    [[ $(pixels 350x56+30+366) != "$clearHint" ]]
    check 'Example | Draft | Recovered | DISPLAY STALLED'
    key Right Return; check 'Example | Recovering'
    [[ $(pixels 350x56+30+366) == "$clearHint" ]]
    kill -STOP "$app"; xdotool key --delay 1 b; sleep .18; kill -CONT "$app"
    check 'Example | Recovering | Recovered | DISPLAY STALLED'
    key Return; check 'Example | Recovering'
    key Right
    key Return; check 'Example | Saved'
    key Up Return; check 'Example | Draft | Interrupted'
    key Down Return; check 'Example | Recovering'
    key Return; check 'Example | Saved | Interrupted'
    key F6; sleep .15
    kill -STOP "$app"; xdotool key --delay 1 b Return; kill -CONT "$app"
    sleep .23; check 'Complete | Final'; [[ $(answer) == "$saved" ]]
    key Return; check Listening; key x; check Stopped
    key 2; key 9; key 9; key m; check Muted
    move 418 335; sleep .1
    held=$(pixels 414x154+434+320)
    key b; check 'Example | Draft'
    key 1 9 m; check 'Example | Draft'
    key b; check Muted
    [[ $(pixels 414x154+434+320) == "$held" ]]
    key Return; check Muted
    key Escape; wait "$app"; unset app
    echo 'PASS: four illustrated endings, draft removal, input isolation and return'
    exit
fi
if [[ $walk == clear ]]; then
    statusHint() { pixels 414x20+434+407; }
    readyHint=$(statusHint)
    key Return; check 'Processing | Draft'
    key x; check 'Stopped | Draft'
    pendingHint=$(statusHint)
    [[ $pendingHint != "$readyHint" ]]
    key Return; check 'Stopped | Final | NO AUDIO'
    [[ $(statusHint) != "$pendingHint" ]]
    key Delete; check Ready
    click 198 38; click 779 377
    original=$(pixels 414x232+434+82)
    click 115 514; check Listening; check 'Processing | Draft'
    key Delete; check 'Complete | Final'
    [[ $(pixels 414x232+434+82) != "$original" ]]
    click 115 514; check Listening; check 'Processing | Draft'
    key r; check 'Stopped | Recovering'
    recoveringHint=$(statusHint)
    [[ $recoveringHint != "$pendingHint" && $recoveringHint != "$readyHint" ]]
    key Return; check 'Stopped | Final | RECONNECTED | NO AUDIO'
    click 765 226; check Ready
    [[ $(pixels 414x232+434+82) == "$original" ]]
    key Return; check Listening; check 'Complete | Final'
    key m; check Muted; key Delete; check Muted
    [[ $(pixels 414x232+434+82) != "$original" ]]
    key Return; check Muted; key m; check Ready
    [[ $(pixels 414x232+434+82) == "$original" ]]
    key Escape; wait "$app"; unset app
    echo 'PASS: settled view reset, pending refusal, mute and retained text route'
    exit
fi
if [[ $walk == activation ]]; then
    before=$(pixels 766x16+30+543)
    kill -STOP "$app"; xdotool key --delay 1 Return; sleep .18; kill -CONT "$app"
    check 'Ready | Offline | DISPLAY STALLED'
    [[ $(pixels 766x16+30+543) != "$before" ]]
    key Right; check Ready
    key F6; check Ready
    [[ $(pixels 766x16+30+543) == "$before" ]]
    for modifier in ctrl alt Super_L; do
        key "$modifier+Return"; check Ready
        move 115 514
        xdotool keydown "$modifier" mousedown 1 keyup "$modifier" mouseup 1
        sleep .14; check Ready
        xdotool mousedown 1 key "$modifier" mouseup 1
        sleep .14; check Ready
    done
    # Separate physical presses (not keyboard auto-repeat) can arrive
    # before the muted state has appeared. Neither can undo that mute.
    kill -STOP "$app"; xdotool key --delay 14 m m; kill -CONT "$app"
    sleep .2; check Muted
    key m; check Stopped
    move 418 512; sleep .1
    kill -STOP "$app"; xdotool key --delay 8 m mousedown 1; kill -CONT "$app"
    sleep .2; check Muted
    xdotool mouseup 1; sleep .15; check Muted
    click 418 512; check Stopped
    key m; check Muted; key alt+m; check Muted
    move 418 512; xdotool mousedown 1 key ctrl mouseup 1; sleep .14; check Muted
    key m; check Stopped
    key Return; check Listening; key ctrl+x; check Stopped
    key Return; check Listening; key ctrl+m; check Muted
    key m; check Stopped; key s; check Ready
    # Private must have been visible before a second press can remove it.
    move 418 312; sleep .1
    policy() { pixels 173x49+490+491; }
    ordinary=$(policy)
    kill -STOP "$app"; xdotool key --delay 14 p p; kill -CONT "$app"
    sleep .2; check Ready
    private=$(policy); [[ $private != "$ordinary" ]]
    key Return; check Listening; check 'Complete | Final | NO AUDIO'
    key p; check Complete
    [[ $(policy) == "$ordinary" ]]
    move 580 514; sleep .1
    kill -STOP "$app"; xdotool key --delay 8 p mousedown 1; kill -CONT "$app"
    sleep .2; xdotool mouseup 1; move 418 312; sleep .15
    [[ $(policy) == "$private" ]]
    click 580 514; move 418 312; sleep .1
    [[ $(policy) == "$ordinary" ]]
    key s; check Ready
    move 606 375; xdotool mousedown 1 key Shift_L mouseup 1
    sleep .16; check Ready
    narrowed=$(pixels 414x24+434+405)
    key shift+2; check Ready
    [[ $(pixels 414x24+434+405) == "$narrowed" ]]
    key 2 9 9; check Ready
    held=$(pixels 414x24+434+405)
    # A display stall retires a click, not a held keyboard modifier.
    # Queue the release with the click so the final SDL state is clear.
    move 470 375
    for modifier in Shift_L ctrl; do
        xdotool keydown "$modifier"; sleep .12
        kill -STOP "$app"; sleep .18; kill -CONT "$app"
        check 'Ready | Offline | DISPLAY STALLED'
        sleep .12
        kill -STOP "$app"
        xdotool mousedown 1 keyup "$modifier" mouseup 1
        kill -CONT "$app"; sleep .24
        if [[ $modifier == Shift_L ]]; then
            [[ $(pixels 414x24+434+405) != "$held" ]]
            click 782 455
        fi
        [[ $(pixels 414x24+434+405) == "$held" ]]
        key s; check Ready
        move 470 375
    done
    key shift+1; check Ready
    move 782 455; xdotool mousedown 1; sleep .1; key shift+3
    xdotool mouseup 1; sleep .14
    [[ $(pixels 414x24+434+405) != "$held" ]]
    click 782 455
    [[ $(pixels 414x24+434+405) == "$held" ]]
    key ctrl+1; check Ready
    move 470 375; xdotool mousedown 1 key alt mouseup 1; sleep .15
    [[ $(pixels 414x24+434+405) == "$held" ]]
    key 1; check Ready
    # Queue two events together, well inside the stall watchdog. The
    # changed pixels prove the first action was actually accepted.
    batch() {
        local crop=$1 before
        before=$(pixels "$crop")
        kill -STOP "$app"
        xdotool key --delay 1 "$2" Return
        kill -CONT "$app"
        sleep .22
        [[ $(pixels "$crop") != "$before" ]]
        check "$3"
    }
    batch 374x38+30+19 g Ready
    batch 370x22+454+136 Tab Ready
    batch 374x38+30+19 s Ready
    batch 374x38+30+19 q Ready
    for sample in t u a; do batch 370x22+454+136 "$sample" Ready; done
    key Return; check 'Silent | Offline'
    batch 370x22+454+136 w Ready
    for output in 2 9 9 1 3 shift+1 shift+2 shift+3; do
        batch 414x154+434+320 "$output" Ready
    done
    for x in 481 625 790; do
        before=$(pixels 414x154+434+320)
        move "$x" 335; sleep .1
        kill -STOP "$app"; xdotool mousedown 1 mouseup 1 key --delay 1 Return; kill -CONT "$app"
        sleep .22; check Ready
        [[ $(pixels 414x154+434+320) != "$before" ]]
    done
    batch 176x46+490+492 p Ready
    key m; check Muted
    batch 124x46+358+492 m Stopped
    key Return; check Listening; check 'Complete | Final'
    batch 414x112+434+202 Delete Ready
    key g; check Ready
    # Pointer down in the old batch must not finish on the new frame.
    move 115 514
    kill -STOP "$app"; xdotool key --delay 1 s mousedown 1; kill -CONT "$app"
    sleep .18; xdotool mouseup 1; sleep .18; check Ready
    click 115 514; check Listening; key x; check Stopped
    key Escape; wait "$app"; unset app
    echo 'PASS: fresh presentation after scenario, language, route, privacy and unmute'
    exit
fi
if [[ $walk == minimum || $walk == compact ]]; then
    if [[ $walk == compact ]]; then
        # Verify the original client, before any manual resize.
        key Return; check Listening; key x; check Stopped
        key s; check Ready
    fi
    xdotool windowsize --sync "$w" 549 350; check 'Enlarge window to 550 x 350'
    key Return; check 'Enlarge window'
    xdotool windowsize --sync "$w" 550 349; sleep .2; check 'Enlarge window to 550 x 350'
    key Return; check 'Enlarge window'
    xdotool windowsize --sync "$w" 550 350; scale=50; check Ready
    idle=$(eyes)
    sleep .42
    [[ -n $idle && $(eyes) != "$idle" ]]
    click 338 38; click 760 228; click 115 514; check Listening
    [[ $(eyes) != "$idle" ]]
    check 'Silent | Offline'
    click 725 264; check Ready
    click 781 335; click 115 514; check Listening
    check 'Processing | Draft'; draft=$(answer)
    check 'Complete | Final'; [[ $(answer) != "$draft" ]]
    click 115 514; check Listening; click 289 514; check Stopped
    key Escape; wait "$app"; unset app
    echo 'PASS: minimum size, undersize refusal, eyes, pointer and guided text'
    exit
fi
if [[ $walk == resize ]]; then
    resize() { xdotool windowsize --sync "$w" "$1" "$2"; sleep .18; }
    key Return; check Listening
    xdotool windowmove "$w" "$(("${screen%x*}"-56))" 16
    check 'Move face on screen'
    key Return; check 'Move face on screen'
    xdotool windowmove "$w" 14 12
    check 'Stopped | Offline | WINDOW CHANGED'
    sleep .16; check 'Stopped | Offline'
    key Return; check Listening
    resize 660 420; scale=60; check 'Stopped | Offline | WINDOW CHANGED'
    move 115 514; xdotool mousedown 1; sleep .1
    resize 704 448; scale=64; move 115 514; xdotool mouseup 1
    sleep .15; check 'Stopped | Offline'
    click 114 516; check Listening; check 'Processing | Draft'
    resize 440 280; check 'Enlarge window'
    key Return; check 'Enlarge window'
    resize 704 448; check 'Stopped | Final | WINDOW CHANGED'
    # The 660x420 panel inside this wide window has 55px side margins.
    resize 770 420
    xdotool mousemove --window "$w" 32 386 click 1
    sleep .18; check 'Stopped | Final'
    xdotool mousemove --window "$w" 145 386 click 1
    check Listening; check 'Speaking | Final'
    resize 660 420; scale=60; check 'Stopped | Final | WINDOW CHANGED'
    click 114 516; check Listening; click 284 516; check 'Stopped | Offline'
    key Escape; wait "$app"; unset app
    echo 'PASS: dynamic size, pending click, undersized, letterbox, silent settlement and fresh opt-in'
    exit
fi
if [[ $walk == context ]]; then
    phrase() { pixels 370x19+452+136; }
    for language in 734 802; do
        click 338 38; click "$language" 108; click 770 225
        original=$(phrase)
        click 114 516; check Listening; check 'Silent | Offline'
        click 725 264; check Ready
        [[ $(phrase) != "$original" ]]
        weather=$(phrase)
        click 784 375; click 114 516; check Listening; check 'Complete | Final'
        today=$(answer)
        move 420 385; sleep .1
        firstStart=$(pixels 206x46+30+492)
        click 114 516; check Listening
        click 292 516; check 'Stopped | Offline'
        [[ $(phrase) == "$original" && $(pixels 206x46+30+492) != "$firstStart" ]]
        click 114 516; check Listening
        [[ $(phrase) == "$original" ]]
        check 'Processing | Draft'; check 'Complete | Final'
        [[ $(answer) != "$today" ]]
        key Return; sleep .15; check 'Complete | Final'
        if [[ $language == 734 ]]; then
            move 115 514; xdotool mousedown 1
            key Delete; check Ready
            xdotool mouseup 1; sleep .16; check Ready
        else
            key Right Right Right Right Right Right Right; check Complete
            key Return; check Ready
            key Return; sleep .16; check Ready
            key alt+F6; key Return; sleep .16; check Ready
            key F6; check Ready
        fi
        [[ $(phrase) == "$original" ]]
        key Return; check Listening; check 'Silent | Offline'
        key w; check Ready
        [[ $(phrase) == "$weather" ]]
        key g; check Ready
        [[ $(phrase) != "$weather" && $(phrase) != "$original" ]]
    done
    key Escape; wait "$app"; unset app
    echo 'PASS: ambiguous sample compared with weather context, both languages'
    exit
fi
if [[ $walk == navigation ]]; then
    root=$(xdotool search --maxdepth 0 --name '.*' | head -1)
    startbox() { pixels 212x52+27+489; }
    key ctrl+KP_Enter; check Ready
    key m; check Muted; key KP_Enter; check Muted
    key m; check Stopped; key s; check Ready
    # A keypad press must not opt in to an unseen script.
    kill -STOP "$app"; xdotool key --delay 1 g KP_Enter; kill -CONT "$app"
    sleep .2; check Ready
    key KP_Enter; check Listening; key x; check Stopped
    key s; check Ready
    key Right Right Right Right; check Ready
    key KP_Enter; check 'Example | Draft'
    key KP_Enter; check 'Example | Recovering'
    key Down; check 'Example | Recovering'
    key Return; check Ready
    # Back restores the Recovery outline, not Start.
    key Return; check 'Example | Draft'
    key b; check Ready
    key F6; check Ready
    key Right Right; check Ready
    key Return; check Ready
    idle=$(startbox)
    # Guided -> Silence -> Recovery -> DE -> EN -> three once choices -> three
    # permanent choices -> Start. Hidden samples and Link are skipped.
    key Right Right Right Right Right Right Right Right Right Right
    check Ready; [[ $(startbox) == "$idle" ]]
    key Right; check Ready; [[ $(startbox) != "$idle" ]]
    xdotool windowfocus "$root"; sleep .15
    xdotool windowfocus "$w"; sleep .18
    key KP_Enter; check Ready
    [[ $(startbox) == "$idle" ]]
    key Left Left Left Left; check Ready
    [[ $(startbox) != "$idle" ]]
    key Return; check Listening
    key Return; check Listening
    key Down; sleep .1; key KP_Enter; check 'Stopped | Offline'
    key Return; check Stopped
    # After an invalidated focus, Enter never defaults to Start.
    key Left Left Left Left; sleep .12
    kill -STOP "$app"; key Return; sleep .24; kill -CONT "$app"
    sleep .2; key Return; check Stopped
    key F6; sleep .1; key Return; check Listening
    key x; check Stopped
    move 115 514; xdotool mousedown 1; key F6; xdotool mouseup 1; sleep .15
    check Stopped
    key m; check Muted
    move 418 512; xdotool mousedown 1; key Right; xdotool mouseup 1; sleep .15
    check Muted
    key Escape; wait "$app"; unset app
    echo 'PASS: arrow traversal, visible focus, explicit start/stop, blur and stall invalidation'
    exit
fi
if [[ $walk == once ]]; then
    hint() { pixels 340x20+434+407; }
    receipt() { pixels 238x21+451+221; }
    key shift+3; check Ready
    keyboardOnce=$(hint)
    key Left Left Left Left Left; check Ready
    key Return; check Ready
    [[ $(hint) != "$keyboardOnce" ]]
    key F6; check Ready
    move 782 455
    kill -STOP "$app"; xdotool key --delay 1 shift+3 mousedown 1; kill -CONT "$app"
    sleep .18; xdotool mouseup 1; sleep .16
    [[ $(hint) == "$keyboardOnce" ]]
    click 782 455
    [[ $(hint) != "$keyboardOnce" ]]
    click 481 335; localOnce=$(hint)
    click 631 335; phoneOnce=$(hint)
    click 785 335; textOnce=$(hint)
    [[ $localOnce != "$phoneOnce" && $localOnce != "$textOnce" && $phoneOnce != "$textOnce" ]]
    click 198 38; click 802 108; check Ready
    [[ $(hint) == "$textOnce" ]]
    click 338 38; click 750 225; click 115 514; check 'Silent | Offline'
    [[ $(hint) == "$textOnce" ]]
    click 81 38; click 735 108; click 115 514; check 'Complete | Final | NO AUDIO'
    [[ $(hint) != "$textOnce" ]]
    settled=$(receipt); next=$(hint)
    click 781 374; click 481 335
    explicitText=$(hint)
    click 603 378
    [[ $(receipt) == "$settled" && $(hint) != "$next" ]]
    click 620 455; click 620 455
    held=$(hint)
    click 481 335; click 782 455
    [[ $(hint) == "$held" ]]
    click 114 516; check Listening; check 'Complete | Final | NO AUDIO'
    [[ $(hint) == "$held" ]]
    click 481 335
    temporary=$(hint)
    [[ $temporary != "$held" && $temporary != "$explicitText" ]]
    click 114 516; check Listening; check 'Speaking | Final'
    [[ $(hint) == "$temporary" ]]
    click 289 515; check 'Stopped | Final | MOCK VOX'
    localReceipt=$(receipt)
    [[ $(hint) == "$held" ]]
    click 114 516; check Listening; check 'Complete | Final | NO AUDIO'
    silentReceipt=$(receipt)
    [[ $silentReceipt != "$localReceipt" ]]
    [[ $(hint) == "$held" ]]
    click 781 374; click 584 515
    click 631 335; phonesThenText=$(hint)
    click 473 378; click 785 335; textThenPrivate=$(hint)
    click 481 335
    fullHint() { pixels 414x20+434+407; }
    doublePrivate=$(fullHint)
    [[ $(hint) != "$textThenPrivate" ]]
    click 114 516; check Listening
    [[ $(fullHint) == "$doublePrivate" ]]
    check 'Complete | Final | NO AUDIO'
    click 631 335
    private=$(hint)
    [[ $private != "$phonesThenText" ]]
    click 114 516; check Listening; check 'Headphones | Final'
    [[ $(hint) == "$private" ]]
    click 620 455; check 'Stopped | Final | OUTPUT CHANGED | MOCK HEADSET'
    [[ $(receipt) != "$localReceipt" && $(receipt) != "$silentReceipt" ]]
    click 114 516; check Listening; check 'Complete | Final'
    click 584 515; click 784 335
    [[ $(hint) != "$private" ]]
    click 114 516; check Listening; check 'Complete | Final'
    click 114 516; check Listening; check 'Speaking | Final'
    key Escape; wait "$app"; unset app
    echo 'PASS: pointer overrides, keyboard undo, held and private text, loss and persistent return'
    exit
fi
if [[ $walk == silence ]]; then
    meter() { pixels 414x20+434+407; }
    key Return; check Listening; spokenMeter=$(meter)
    key x 3 Return; check Listening; textHint=$(meter)
    [[ $spokenMeter != "$textHint" ]]
    check 'Processing | Draft'; [[ $(meter) == "$textHint" ]]
    check 'Complete | Final | NO AUDIO'
    key 1; check Complete
    click 338 38
    result() { pixels 370x22+452+280; }
    initial=$(result)
    click 114 516; check Listening
    noChat=$(meter); running=$(result)
    [[ $noChat != "$spokenMeter" && $noChat != "$textHint" ]]
    key m; check Muted
    muted=$(result)
    [[ $muted != "$initial" ]]
    key Return; check Muted; key m; check Stopped
    interrupted=$(result)
    [[ $interrupted != "$muted" && $interrupted != "$initial" ]]
    click 631 335; pending=$(meter)
    key Return; check Listening
    [[ $(result) != "$running" && $(meter) == "$pending" ]]
    check 'Silent | Offline'
    [[ $(meter) == "$pending" ]]
    click 782 455
    for x in 500 630 766; do
        click "$x" 228; check Ready
        click 114 516; check Listening; check 'Silent | Offline'
        [[ $(result) != "$initial" && $(result) != "$interrupted" ]]
    done
    completed=$(result)
    key m; check Muted; key w; check Muted
    [[ $(result) == "$muted" ]]
    key m; check Stopped; key w; check Stopped
    [[ $(result) != "$completed" && $(result) != "$interrupted" ]]
    key Return; check Listening; check Silent
    [[ $(result) == "$completed" ]]
    key r; check Stopped; key w; check Stopped
    [[ $(result) != "$completed" ]]
    key Tab p 2
    for sample in u t a; do
        key "$sample" Return; check Listening; check 'Silent | Offline'
    done
    key s Return; check Listening; check 'Headphones | Final'
    key Escape; wait "$app"; unset app
    echo 'PASS: silence samples, mute, private route, explicit return to Single'
    exit
fi
if [[ $walk == guided ]]; then
    prior() { pixels 370x20+454+162; }
    click 198 38
    click 112 516; check Listening; check 'Processing | Draft'
    key Return; check 'Speaking | Final'; key x; check 'Stopped | Final'
    first=$(answer)
    next=$(prior)
    key m Return; check Muted; key m; check Stopped
    [[ $(answer) == "$first" && $(prior) == "$next" ]]
    click 112 516; check Listening
    history=$(prior)
    [[ $history != "$next" ]]
    check 'Processing | Draft'
    draft=$(answer)
    [[ $(prior) == "$history" ]]
    key r; check 'Stopped | Final'
    [[ $(prior) == "$history" && $(answer) != "$draft" && $(answer) != "$first" ]]
    key Return; sleep .2; check 'Stopped | Final'
    key Tab 3 Return; check Listening; check 'Complete | Final'
    key Return; check Listening; check 'Processing | Draft'
    [[ $(prior) != "$history" ]]
    check 'Complete | Final'
    key g 1 Return; check 'Processing | Draft'; key r; check 'Stopped | Final'
    key Return; check 'Speaking | Final'; key x; check 'Stopped | Final'
    key s; check Ready
    key Escape; wait "$app"; unset app
    echo 'PASS: guided DE/EN prior, draft and final pixels, mute, Stop, recovery and text only'
    exit
fi
idle=$(eyes)
sleep .42
[[ -n $idle && $(eyes) != "$idle" ]] || { echo 'idle face did not move'; exit 1; }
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
    if [[ $action == r ]]; then check 'Stopped | Final | RECONNECTED'; fi
    [[ $(answer) == "$final" ]]
done
key Return; check 'Processing | Draft'; key r; check 'Stopped | Final'
[[ $(answer) == "$final" ]]
key Tab p 2 Return; check Listening; check 'Headphones | Final'
english=$(answer)
[[ $english != "$final" ]]
key 9; check 'Stopped | Final | OUTPUT CHANGED'; key 9 Return; check Listening
check 'Processing | Draft'; check 'Complete | Final'
[[ $(answer) == "$english" ]]
key p 1 Return; check Listening; key m; check Muted; key Return; check Muted
key m; check Stopped
# The main flow must also work without memorizing shortcuts.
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
key p 1
# Isolated X11 only. Unmapping the window makes the SDL X11 backend
# deliver MINIMIZED; mapping it again delivers RESTORED without a WM.
root=$(xdotool search --maxdepth 0 --name '.*' | head -1)
blur() { xdotool windowfocus "$root"; sleep .12; xdotool windowfocus "$w"; sleep .16; }
hide() { xdotool windowunmap "$w"; sleep .16; xdotool windowmap "$w"; xdotool windowfocus "$w"; sleep .2; }
stall() {
    kill -STOP "$app"
    if [[ $# -gt 0 ]]; then key "$@"; fi
    sleep .25
    kill -CONT "$app"
    sleep .24
}
key Return; check Listening
blur; check 'Stopped | Offline | FOCUS LOST'
key Return; check Listening
hide; check 'Stopped | Offline'
# Wait beyond a hidden idle timeout. First fresh opt-in after restore
# must be usable without repeating the action.
xdotool windowunmap "$w"; sleep .7
xdotool windowmap "$w" windowfocus "$w"; sleep .08
key Return; check Listening; key x; check 'Stopped | Offline'
# A press queued against a stalled window cannot opt in on resume.
stall Return
check 'Stopped | Offline'
key Return; check Listening
stall
check 'Stopped | Offline | DISPLAY STALLED'
move 112 515; xdotool mousedown 1
blur
xdotool mouseup 1
sleep .15; check 'Stopped | Offline'
# Hold a start press across a stall; release alone cannot opt in.
move 112 515; xdotool mousedown 1; sleep .1
stall
xdotool mouseup 1; sleep .18; check 'Stopped | Offline'
# A newer keyboard action takes precedence over an unfinished click.
move 112 515; xdotool mousedown 1; sleep .1; key x
xdotool mouseup 1; sleep .15; check 'Stopped | Offline'
move 418 512; xdotool mousedown 1; sleep .1; key m; check Muted
xdotool mouseup 1; sleep .15; check Muted
key m; check Stopped
# A pending mute remains conservative across a different shortcut.
move 418 512; xdotool mousedown 1; sleep .1; key Return; check Listening
xdotool mouseup 1; check Muted
key m; check Stopped
# Focus returns with Enter already queued, not a new opt-in.
xdotool windowfocus "$root"; sleep .12
kill -STOP "$app"
xdotool windowfocus "$w" key Return; sleep .2
kill -CONT "$app"; sleep .2; check 'Stopped | Offline'
key Return; check Listening; stall m; check Muted
stall m; check Muted
key m; check Stopped
key Return; check Listening; stall x; check Stopped
key Return Return Return; check Listening; check 'Processing | Draft'
hide; check 'Stopped | Final'
key Return; check 'Speaking | Final'; blur; check 'Stopped | Final'
xdotool keydown Return
check Listening; check 'Speaking | Final'; check 'Complete | Final'
sleep .45; xdotool keyup Return; check 'Complete | Final'
echo 'PASS: focus, minimize, stale opt-in, stalled listening and key repeat'
# Shift on press is a ceiling on scope even if released before click.
key 2 9 9
hint=$(pixels 414x24+434+405)
xdotool keydown Shift_L; move 472 378; xdotool mousedown 1
sleep .1; xdotool keyup Shift_L; sleep .1; xdotool mouseup 1; sleep .12
key Return; check 'Speaking | Final'; check 'Complete | Final'
[[ $(pixels 414x24+434+405) == "$hint" ]] || { echo 'persistent hold was lost'; exit 1; }
key Return; check Listening; check 'Complete | Final'
key 1
key Escape; wait "$app"; unset app
echo 'PASS: private display, synthetic eyes, draft/final pixels, Stop, recovery, loss and mute'
