# Vox Studio

Open `web/index.html` directly from your checkout, not the GitHub HTML source
viewer. Keep its CSS and JavaScript files alongside it. No listener, DNS
entry, web account, external asset or package installation is required.
There is no device-hosted `vox.local` endpoint yet.

## Configure a simulator

1. Select one of three independent room profiles. The room menu, name,
   color and controls update locally. The preview approximates the C++ face;
   its scene selector and animation pause do not change the export.
2. Choose a personality, motion pack, single eye color, default home view,
   display brightness and power saving. Quiet mode and sample briefing are
   optional. Schedule times use the simulator host's local clock.
3. **Export profile** downloads the selected room as `vox.txt`. Use a clear
   local filename per room. Reloading the page discards edits. No credentials,
   Wi-Fi details or message history go into this file. Names, routines and
   optional birthday month/day can still be personal; keep exports private.
4. From the repository root, run:

```sh
bash build.sh
./build/vox --profile /path/to/vox.txt
```

The desktop-only reader accepts bounded v1 and v2 exports. Studio writes v2.
Use only your own trusted profiles: they contain simulator grants. Put the profile
first; later schedule flags override its times. Invalid values, missing fields
and trailing data fail before SDL starts. No actions, remote addresses, scripts
or hardware assignments are loaded. The file is not sent to Relay or an ESP.

The simulator selects seasonal effects from local date: December 24–26 for
snow, December 31 and January 1 for fireworks, with birthday overriding both.
Check the eyes view with weather off. Use the preview menu to inspect each
effect out of season. Nightstand is a dim RGB clock, **not** screen off.
Eco mode reduces repeated draws to approximately 8 fps after 30 seconds idle.
The local listening indicator always overrides dimming, nightstand and themes.

## Apps and agent controls (desktop simulation)

In **Appearance**, pick a home view, disable optional apps or draw a floating
8×8 tile. **K** cycles enabled views. Planetarium uses a stylized globe and
an approximate lunar phase from the host clock. Monitor and Visualizer are
generated demonstrations, not server data or microphone input.

Under **Atrium-Relay**, set access separately for each mock speaker:

| Level | Adds |
| --- | --- |
| Off | No control actions (does not disable chat) |
| Expressions | Named moods only; default for Inbox and Planner |
| Apps | Enabled views, waveform, theme, motion, weather and seasonal switch |
| Full | Screen, profile, volume, brightness, focus, timers, schedules, notices, quiet modes and playback stop; default for Actuarius |

Export the profile and try a simulated agent turn:

```sh
./build/vox --profile /path/to/vox.txt --action app=planetarium --action brightness=65
```

Press and release Space. Up to 16 actions run once on the first synthetic
reply; acceptance is printed to stderr. Tab before Space selects a specialist
for one turn. During a reply F7–F12 request planetarium, monitor, visualizer,
dreams, art and eyes respectively. Views appear on return to idle. Settings
last in memory, not in the original file. Interrupt stops further actions,
not changes already applied.

See `firmware/src/controls.hpp` and `Vox::control` for the allowlist. Examples:
`timer=90` (seconds), `focus=start`, `cancel=1` (slot 1–4), `alarm=07:30`,
`bed=off`, `quiet=1`, `volume=40`, `mood=curious`, `screen=bedtime`,
`stop=playback`. Stop flushes local output, not the conversation.

Only the current local turn and bound speaker may act. Commands are numbered
from one; duplicates, gaps and stale turns are rejected. No unattended control,
capture, unmute, approvals, permission edits, updates or outside device access.
This is not authentication or a Relay protocol. A live adapter would need
trusted identity, owner grants and fresh session binding across boots.

## Playground: not connected

| Page | How to exercise it |
| --- | --- |
| Routines | Arm the plant reminder, then simulate arriving home. No location tracking. |
| Atrium-Relay | Toggle busy, continue the sample PC thread, trigger a ten-second phone ring status, or switch the simulated TV app and playback state. |
| Intercom in Atrium-Relay | Send a fixed announcement, select the indicated next room, then dismiss it. No recorded messages. |
| Network | Disable the access point, disconnect, watch exponential backoff and re-enable it. Missed commands are discarded. |
| Voice & audio | Run the three calibration steps with and without clipping injected. The generated pair has a known inter-channel delay; the level suggestion is illustrative only. |
| Diagnostics | Inspect synthetic stereo peak, clipping and clock checks. This does not read hardware. |
| Firmware updates | Start a trial boot. Confirm within ten seconds, fail immediately or allow timeout. An invalid fixture must not change slots. Reload resets both slots. |

Browser fixtures share one local lab, not a network connection to the SDL
process. F6 independently exercises the portable retry scheduler in SDL.
It discards the old audio session before retrying. D cancels retries and
manually toggles the link. A real Wi-Fi link must **not** be treated as
permission to reopen a conversation or speaker session.

## Checks

`bash build.sh studio` uses Node.js and the C++ compiler, without SDL or
npm packages. It checks scripts, fictional workflows, retry timing, rollback,
calibration and loading the JS export through the actual C++ reader.
`bash build.sh test` exercises the portable renderer and reports host sizes.
The [capacity note](capacity.md) separates measured host memory from hardware
estimates. No OTA image, real Wi-Fi driver, live speech processing or device
pairing is part of this demo.
