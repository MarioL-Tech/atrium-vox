# Offline development

Run from the Vox checkout. No downloaded project dependencies or Relay checkout
are required. Use Bash, a C++17 compiler, pkg-config and SDL2 development files
(SDL2-compatible implementation works). On NixOS with these packages available
locally, enter `nix-shell -p gcc pkg-config SDL2`. On other Linux distributions
use the corresponding compiler, pkg-config and SDL2 headers/libraries.

```sh
bash build.sh test   # compiler only; assertions and build/state-*.ppm
bash build.sh sim    # desktop SDL2 executable
./build/vox
```

`bash build.sh` runs both build steps. Reference host: GCC 15.3.0 and
sdl2-compat 2.32.68. Optional GIF regeneration with ImageMagick 7 after tests:

```sh
build/check --demo | magick -delay 10 ppm:- -loop 0 -layers Optimize docs/vox.gif
```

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
focus loss and turn retirement. A late greeting may be cut short. The voice
choice is not an embedded or Relay TTS decision.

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
  `sleepy`. Optional arguments bound motion intensity (1–100), duration
  (200–10000 ms, at most the turn lifetime), ring color (teal, violet, gold,
  blue), effect (still, breathe, ripple) and a pre-playback silent reaction.
  Bind the original
  reply ticket at dispatch, never relabel a late callback. Ignore unknown
  values. No transcript parsing, arbitrary animations, command execution or
  approval. The hint clears at retirement; only the simulator topic selector
  persists across turns.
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
  audio or mood hints. No transport, address, pairing, credentials, ASR or TTS
  placement is selected. Local tickets are process-only and not credentials.
  Future integration needs separate capture/playback authority, fresh session
  binding across restart, and approved public output. Treat revocation as link
  loss. Never retry an utterance, replay a snapshot or cancel chat on stop.
  Submit final text once at one trusted boundary. Speech is never approval.
  Keep audio transient, and credentials, recordings and transcripts out of logs.
