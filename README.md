# Atrium-Vox

Atrium-Vox is a round-screen companion with animated turquoise eyes, push-to-talk
controls and local routines. **Actuarius is the default companion.** Try the
C++17 desktop simulator without an ESP32, an account or a network connection.

On NixOS see [the Linux flake](docs/nix.md) for a source-only export,
simulator package, developer shell and offline tests. On other Linux
distributions use [the regular build](docs/setup.md); Nix is optional.

See the [Atrium integration plan](docs/ecosystem.md) for shared server-side
speech services, cross-device chat and local privacy controls.

**Hardware target: ESP32-C3 SuperMini.** The enclosure design is complete.
The [ESP-IDF USB probe](docs/native.md) passed its synthetic self-test on a
bare 4 MiB ESP32-C3. The interactive simulator runs on the desktop.
Conversation, AI choices and cross-device actions are simulated. The probe
does not drive the display, microphones, amplifier or radios.

An [experimental Wi-Fi onboarding target](docs/onboarding.md) is separate
from the USB probe. Initial USB pairing, setup AP, browser configuration
and Wi-Fi join/save passed on a C3 SuperMini. USB status confirmed Wi-Fi
reconnection after a firmware update and reset, not yet after power loss.
The tester opened the device-hosted Studio editor over its temporary
protected setup network, not the home LAN.

An optional [local HTTPS Studio prototype](docs/lan.md) targets
`https://vox.local/` after explicit USB enrollment. The ESP32-C3 rejoined
Wi-Fi after the update and the tester confirmed browser access at that address.
Release 3 adds remembered browser pairing via USB or a one-time code,
plus live memory, Wi-Fi and uptime diagnostics. No owner key to manage.
Release 4 adds direct HTTPS access by local IPv4 address. With release 5,
a paired browser can use **Pair another device** to share access over Wi-Fi.
Try the [phone-only setup and QR preview](docs/onboarding.md) with
`bash build.sh onboarding` and `./build/onboarding`. A blank simulated
device shows its Wi-Fi QR automatically. No button on Vox is required.
Keyboard shortcuts simulate phone and network events. First enrollment
and recovery on the actual board still require USB.
The regular setup build has no LAN server.

The separate [signed OTA prototype](docs/ota.md) adds an authenticated
firmware upload to HTTPS Studio. Release 1 booted on a C3 after USB
installation with the rollback-enabled bootloader. The tester confirmed
the wireless update to release 2. Rollback remains untested on hardware.
The regular LAN build cannot install this feature wirelessly.

Run the [offline demo](docs/setup.md) to preview reactions and routines.

## Vox Studio

Try [apps and agent control](docs/studio.md#apps-and-agent-controls-desktop-simulation)
in the desktop simulator. Set per-speaker permissions, draw pixel art and switch
views during a synthetic reply. No live agent or hardware connection is required.

Open [web/index.html](web/index.html) **from a local checkout** in your
browser. No server, npm install, device login or Wi-Fi password required.
Choose a room, adjust the live preview and export a profile. Load it with
`./build/vox --profile /path/to/vox.txt`. Actuarius remains the default.

Use the [Studio guide](docs/studio.md) to try the animated preview locally.

Studio's playground uses fictional data for intercom, arrival reminders,
phone ringing, conversation handoff, TV control, network recovery,
diagnostics and update rollback. These controls do not operate real devices.
See [Studio instructions](docs/studio.md) and [SuperMini memory budget](docs/capacity.md).

## Virtual Vox: offline conversation demos

For **real microphone input** see [Voice conversation](docs/talk.md).
The separate owner-operated app uses local CPU recognition, a scoped
Actuarius session and optional local speech. It starts with the mic off.
Open-topic conversations require a [separate opt-in](docs/talk.md#open-conversation--one-explicit-session);
the earlier narrow modes do not expand their sharing scope.
The demos below remain synthetic.

With the [desktop dependencies](docs/virtual.md), run:

```sh
bash build.sh virtual
./build/virtual-vox
```

Click **Start one turn** or press **Enter** to opt into one synthetic
question. Click **DE** or **EN** to choose the language. **Single** is
the default. In **Guided**, start a follow-up separately while the first
answer stays visible. **Silence** shows prepared examples where no chat
is submitted. These are scripted decisions, not speaker recognition.
**Recovery** shows what happens to a draft after a lost connection.
Choose an ending, step through it, then use **Back to demo**.

Try **Text once** to keep just the next reply silent, then check the
displayed return destination. **Stop** or **X** stops
the simulated audio without cancelling the text. No microphone, speaker,
account, model or server is used. See [Virtual Vox](docs/virtual.md)
for private headphone and interruption checks.

The separate [offline Relay trial](docs/virtual.md#one-german-turn-through-disposable-offline-relay)
starts a temporary test chat on isolated loopback. A private SDL window
sends one generated German question and displays the actual draft and
saved reply. The test uses a known transcript and a fake worker, not a
microphone or live model. It leaves a synthetic screenshot in `build/`.

## Quick start

From the repository root with a C++17 compiler, Bash, pkg-config and SDL2 development files:

```sh
bash build.sh
./build/vox
```

The two turquoise oval eyes sit inside a thin ring that brightens and pulses
while listening. **W** switches to a separate CAD waveform view.
Hold **Space** to simulate push-to-talk. Release for a mock reply.
**X** stops local output, **M** toggles the simulated mute switch, **D** drops or
restores the mock link, **Esc** exits. Press Space during a reply to interrupt
and start a new input. The default simulator is silent. For optional spoken
greetings, see [the offline voice build](docs/setup.md#optional-desktop-greetings).

### Bedtime and screen control

Press and release **Space**, then during that mock reply press **B** for
“I'm going to bed” or **O** for “Turn off the screen”. Bedtime closes the eyes,
shows GOOD NIGHT, reduces reply volume and fades the ring over 2.6 seconds.
Screen off blanks immediately. Neither stops the reply or puts Vox to sleep.
The screen stays dark across reconnects. Hold **Space** for another turn:
the listening indicator returns while held, then goes dark on release.
Press **U** during that new reply to simulate “Turn the screen back on”,
or **L** anytime for local wake, even when muted or disconnected.
**G** wakes Vox with a morning animation and ends bedtime quiet mode.
**J** toggles the optional sample briefing for the next morning greeting:
weather, an appointment, important email count and unfinished tasks.
These are simulated choices, not live speech recognition. No always-on mic.

### Expressions

Choose a scripted topic before or during a reply to preview a future AI choice:

| Key | Example topic | Expression |
| --- | --- | --- |
| 1 | General | Neutral, soft blinking and rhythmic movement |
| 2 | Puzzle | Curious, tilted eyes and searching gaze |
| 3 | Good news | Joyful, bouncing squint |
| 4 | Difficult day | Caring, slower movement and closer eyes |
| 5 | Discovery | Excited, wide eyes and twinkling accents |
| 6 | Mystery | Confused, one smaller eye |
| 7 | Joke | Laughing, bouncing squint |
| 8 | Late evening | Sleepy, slowly drooping eyes |
| F1 | Sarcasm | Side-eye |
| F2 | Compliment | Turquoise hearts |
| F3 | Mishap | Spinning spirals |
| F4 | Embarrassment | Averted gaze and blush |
| F5 | Complex question | Orbiting eyes |

The topic selector is a simulator fixture, not a classifier or a live AI.
Only processing and speaking take expression hints. The listening ring,
dot and status label are local. No transcripts appear on the screen.
Press **R** before the next turn to request a visual reaction without audio.
**F** cycles Playful, Calm, Professional and Mischievous profiles. While idle
the eyes can double-blink, stretch, follow a drifting particle and get sleepy.
Pressing Space perks them up. Startup draws the ring before opening the eyes.
Expression changes use a blink transition; longer processing adds a bouncing
particle. Studio offers three themes, three motion packs, optional birthday
confetti, holiday snow and New Year fireworks. No wake word or AI calls.

**Conversation mode** is a [buttonless offline prototype](docs/conversation.md).
With one owner opt-in, neither the first sentence nor follow-ups require
a wake phrase. Run `bash build.sh conversation` for synthetic German and
English examples. No microphone or real speech service is connected.

For actual CPU transcription and reply synthesis from synthetic audio,
see the [offline speech pipeline](docs/pipeline.md). It requires a local
multilingual whisper.cpp model, not an account or a microphone.

The separate [wake feasibility test](docs/wake-probe.md) compares two
phrases using synthetic German and English speech only. Run
`bash build.sh wake-probe`. It never starts listening.

### Actuarius and mock handoff

Tap **Space** for Actuarius. **Tab** cycles the next turn through Actuarius,
Inbox and Planner. A specialist selection lasts for **one** submission.
The screen identifies the current bot; the window title previews the next one.
The inner arc is synthetic turn progress, not the progress of a real job.

**V** selects a one-turn demonstration: Vox → phone → PC → TV preview.
The mock destination receives a local ticket, not a transcript. Non-local
routes suppress Vox reply audio and expression hints. There is no device
pairing, real handoff, message delivery or TV playback. See
[the simulator boundary](docs/setup.md#boundaries).

### Reply audio (offline simulation)

The window title shows the mock output. Unlike **V**, changing the audio
destination leaves the conversation and expressions on Vox. The keys below
simulate owner phrases, not speech recognition. No audio is sent to devices.

| Shortcut | Example phrase | Reply output |
| --- | --- | --- |
| Ctrl+F7 | Sprich über Vox | Local (default) |
| Ctrl+F8 | Sprich über meine Kopfhörer | Desktop headphones |
| Ctrl+F9 | Sprich über den Laptop | Laptop |
| Ctrl+F10 | Sprich über den Fernseher | TV speakers |
| Ctrl+F11 | Antworte nur schriftlich | Text only |

Add **Shift** for just the next submission. Otherwise the choice lasts across
agents until changed or the simulator exits. **9** toggles the active reply's
chosen remote output (even a one-time choice), or the next choice when idle.
Losing an active speaker stops its audio without moving it or cancelling
the chat. **If your preferred remote is unavailable, replies stay text-only
even after it reconnects.** The title shows “select speaker” when it is back.
Choose an available speaker again without Shift to restore ongoing speech.
A Shift choice affects one submission only and never clears that hold.
**0** toggles private mode: verified headphones only, otherwise text.
No presence tracking or automatic fallback to Vox.

Keep actual device names, network details, pairing secrets and personal exports
out of the repo. Use the ignored `private/` directory for local profiles.
Review exports and screenshots before sharing; ignore rules are not encryption.

### Local controls

| Key | Action |
| --- | --- |
| T / C | Add a 30-second timer / clear the selected countdown |
| Right arrow | Select the next running timer; the first digit identifies the slot |
| P | Start a 25-minute focus session followed by a 5-minute break |
| K | Cycle eyes, digital, analog, breathing (4 s in / 6 s out) and dim nightstand |
| E | Toggle idle power saving (simulated dimming and lower redraw rate) |
| S | Toggle mock Actuarius busy status |
| F6 | Drop the mock link and start automatic retries; I sets availability |
| Enter | Preview or dismiss the animated visual alarm |
| I | Toggle simulated internet availability independently of the mock link |
| N / Z | Send a test notification / toggle Do Not Disturb |
| Q | Toggle additional quiet mode; automatic quiet hours are 22:00–07:00 local time |
| A | Cycle simulated ambient light through dim, medium and bright |
| H | Cycle sample weather: sun, clouds, rain, off |
| Y | Toggle synthetic music beats at 120 BPM |

Use the idle eyes view for the countdown, weather and beat animation.
Up to four countdowns run together. Gold dots count completed focus sessions
in this run (up to 12 dots). Progress and reminders continue
without waking a dark display. Do Not Disturb drops
ordinary notification pulses, not deliberate timers. Nothing fetches real
weather, calendar, music or notifications. The briefing is fictional.

### Daily routines

```sh
./build/vox --bedtime 22:30 --wake 07:00 --alarm 07:10
```

Each local-time option is independent and off by default. Scheduled wake and
alarm explicitly allow the screen to light up. Alarms are **visual only**,
not reliable wake-up alarms. The app must be running. See
[timing and limitations](docs/setup.md#daily-routines).

## Documentation

- [Build, tests and integration boundary](docs/setup.md)
- [Hardware evidence and open questions](hardware/BOM.md)
- [Proposed GPIO map and power checks](docs/wiring.md) · [Wiring diagram](docs/wiring.svg) (unverified)
- [Mechanical assembly guide](docs/assembly.md)
- [Hardware bring-up gates](docs/bring-up.md)

## Distribution

See the [source and release checks](docs/distribution.md). A checkout,
Git history, local profile or build directory is not a public bundle.

## Licensing

No project license has been selected. Do not assume that public access grants
redistribution rights. The reference models and render under
`hardware/electronics/` require separate provenance and license verification.
