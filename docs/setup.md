# Offline development

Run from the Vox checkout. No downloaded project dependencies or Relay checkout
are required. Use Bash, a C++17 compiler, pkg-config and SDL2 development files
(SDL2-compatible implementation works). On NixOS use the
[pinned developer shell and clean source export](nix.md). On other Linux distributions
use the corresponding compiler, pkg-config and SDL2 headers/libraries.

For the clickable **conversation demo**, follow [Virtual Vox](virtual.md)
instead. It has additional host dependencies, uses only generated samples
and dummy outputs, and starts idle:

```sh
bash build.sh virtual
./build/virtual-vox --help
./build/virtual-vox
```

The commands below are separate targets. In particular, `./build/vox`
is the original simulator with different keyboard controls.

```sh
bash build.sh test   # compiler only; assertions and build/state-*.ppm
bash build.sh sim    # desktop SDL2 executable
bash build.sh studio # optional offline browser model and profile checks (Node.js)
bash build.sh relay  # offline text-turn fixture (pkg-config + nlohmann_json)
bash build.sh voice-contract # offline voice contract (also needs mbedcrypto)
./build/vox
```

`bash build.sh` runs the core tests and desktop build. See [Vox Studio](studio.md)
for local profiles and [capacity](capacity.md) for RAM measurements.
Reference host: GCC 15.3.0 and
sdl2-compat 2.32.68. Optional GIF regeneration with ImageMagick 7 after tests:

```sh
build/check --demo | magick -delay 10 ppm:- -loop 0 -layers Optimize docs/vox.gif
```

## Optional Relay compatibility test

Run `bash build.sh relay` with C++17, pkg-config and nlohmann/json (tested
with 3.12.0). On NixOS: `nix-shell -p gcc pkg-config nlohmann_json --run
'bash build.sh relay'`. This target does not need SDL, Relay, a microphone,
network access or a connected device. The JSON dependency is host-only.

The four messages in [the fixture](../tests/relay-draft1.json) are the
synthetic German example supplied by the Relay agent for `atrium.draft1`.
The fixed request ID is for repeatable tests, not live use. Compare against
Relay's `protocol/examples.json` and `protocol/reader.mjs` when the draft
changes. No production transport, credentials or audio messages are implied.

See [the voice draft](voice-draft1.md) for the corresponding synthetic
capture/playback test. It uses Mbed TLS 3.6 Base64 and nlohmann/json on
the host only. Unlike the desktop greeting target, it never opens audio.

## Offline output-loss check

Select TV with Ctrl+F10, submit with Space, then press 9 while the reply
is active. The current audio stops. The next reply is text-only. Press 9
again to simulate reconnection: there is no replay and later replies stay
silent. Ctrl+Shift+F7 permits just one local reply outside private mode.
Choose Ctrl+F7 or another available speaker without Shift to recover
ongoing speech. Private mode (0) always limits speech to verified
headphones. The choice lasts only for this simulator process.

An unavailable one-shot consumes one submission silently; an unaffected
persistent choice then resumes. If the simulated link drops before a
one-shot is used, only its text-only restriction survives for the next
submission. A fresh explicit selection can replace it.

## Optional desktop greetings

The normal build never opens an audio device. For **fixed English greetings
only**, install eSpeak NG development files and data in addition to SDL2
(pkg-config names `espeak-ng`, `sdl2`). Tested with eSpeak NG 1.52.0.1.

```sh
bash build.sh voice  # includes the SDL dummy-output check
./build/vox-voice    # opt in to local speaker output; start at low volume
```

Press **G** for good morning, **J** then **G** to include the sample weather
and focus time, or tap **Space** then **B** for good night. Only those
greetings are audible. The ordinary mock reply tones still go to the peak
meter. The voice build synthesizes short, fixed phrases synchronously in memory,
not transcripts. It clears the SDL queue on interruption, mute, disconnect,
focus loss and turn retirement. Private mode, text-only output and remote
selection suppress local greetings even when the remote is offline.
Changing privacy or output also clears an idle greeting already in the
queue. No greeting is replayed when the route returns. The desktop voice
choice is not an embedded or Relay TTS decision.

## Daily routines

The host supplies local wall time to `Vox::wallTime`. Optional `--alarm`,
`--bedtime` and `--wake` arguments take 24-hour HH:MM and reset on exit.
There is no network time lookup. A schedule fires only when the process
observes the chosen minute and at most once per local date per run, including
a repeated hour. No catch-up after a missed minute. During PTT, bedtime and
wake events are skipped. A visual alarm lasts up to one minute and never
replaces listening or mute. Avoid overlapping schedules. Scheduled events
do not synthesize speech. Manual G/B greetings are separate.

The clocks, breathing animation and four timer slots work without the mock
link. Countdown time uses monotonic milliseconds. An occupied slot is never
overwritten: clear a slot with C if all four are in use. The Pomodoro preset
is one 25-minute focus plus one 5-minute break. The alarm is visual and is
not intended for safety-critical reminders. The simulated internet indicator
does not check the host's connection.

## Boundaries

- `firmware/display/face.hpp` draws RGB565 horizontal spans at 240×240. The
  optional waveform uses CAD Voice 11 through 1 colors and relative lengths
  instead of the eyes. Idle blinks, gaze and waveform use a local clock.
  No board rotation or display driver is assumed. Batch spans or use tiles for
  hardware; measure refresh, tearing and bus usage.
- `firmware/src/vox.hpp` expects serialized events. Boot disconnected and
  muted. Only an eligible press starts simulated input. Release submits once;
  mute, interruption, focus loss or disconnect discards it. A hardware port
  must light the indicator before enabling RX, stop and clear RX on exit,
  enforce independent physical mute, and prioritize cutoff over rendering.
- `firmware/audio/output.hpp` queues at most three synthetic 480-sample
  blocks. Sequence starts at zero; a gap, duplicate, overflow or age ≥60 ms
  at consumption retires the output. Stop invalidates the ticket, silences
  the sink and wipes the queue before requesting synthesis stop. The mock
  meter measures peaks only; no real sound, DMA or silence latency is tested.
- `firmware/communication/mock.hpp` substitutes for both a reply source and
  an expression chooser. A future trusted adapter could map a model's
  structured selection to `suggest(currentTicket, hint)` using only
  `neutral`, `curious`, `joyful`, `caring`, `excited`, `confused`, `laughing`,
  `sleepy`, `side-eye`, `hearts`, `dizzy`, `shy`, `thinking`.
  Optional arguments bound motion intensity (1–100), duration
  (200–10000 ms, at most the turn lifetime), ring color (teal, violet, gold,
  blue), effect (still, breathe, ripple) and a pre-playback silent reaction.
  Bind the original ticket at dispatch, never relabel a late callback. Ignore unknown
  values. No transcript parsing, arbitrary animations, command execution or
  approval. The hint clears at retirement. Simulator topic and personality
  settings remain until changed.
- `Mock::submitSynthetic` binds one ticket to Actuarius by default, or one
  explicitly selected specialist. A mock phone, PC or TV selection only
  places that ticket in a local fixture slot. It cannot deliver a private
  answer, connect to a client, select media or start playback. Non-local
  turns block reply audio and mood hints immediately. The progress arc is
  generated from fixture steps; changing the bot or destination mid-turn
  cannot redirect the current reply. Disconnect clears mock destinations.
  These are not new protocol messages.
- `firmware/src/companion.hpp` uses monotonic tick deltas for countdowns,
  not wall time. Call tick continuously, even with display off. Night hours,
  bedtime and manual quiet reduce PCM amplitude to 25% without stacking.
  This is attenuation, not a trained whisper voice. The simulator maps mock
  lux to pixel brightness, not hardware backlight current. Real wake, mute,
  display and audio latency still need measurement.
- Display control is separate from mood. The mock passes one typed display
  intent per active reply. A future adapter should only do this for the
  user's own clear request or bedtime statement, not quoted text, third-party
  content, inferred mood or an ambiguous remark. Local wake overrides pending
  decisions. Dark mode lives in RAM, not persistent storage. The simulator
  clears to black; on hardware, verify backlight control and panel wake before
  enabling this feature. Never deep-sleep the controller or arm a wake mic.
- Relay's Vox notes and draft 1 describe a text boundary, not a service for
  audio or mood hints. Plan for [shared server-side STT and TTS](ecosystem.md);
  engines, transport and Relay enrollment remain open. Local tickets are
  process-only and not credentials.
  Future integration needs separate capture/playback authority, fresh session
  binding across restart, and approved public output. Link loss stops audio
  but may allow text recovery; reader revocation also forbids recovery.
  Never retry an utterance, replay audio from a snapshot or cancel chat on stop.
  Submit final text once at one trusted boundary. Speech is never approval.
  Keep audio transient, and credentials, recordings and transcripts out of logs.
