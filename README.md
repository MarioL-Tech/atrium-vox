# Atrium-Vox

Atrium-Vox is a round-screen companion with animated turquoise eyes, push-to-talk
controls and local routines. **Actuarius is the default companion.** Try the
C++17 desktop simulator without an ESP32, an account or a network connection.

**Prototype:** The enclosure design is complete. Firmware logic runs on the
host, not on a verified board. Conversation, AI choices and cross-device actions
are simulated. There is no live assistant, microphone capture or board audio
driver, and this is not a flashable release.

![Vox reactions, listening, focus timer, weather, bedtime and morning](docs/vox.gif)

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
**J** toggles the optional sample briefing for the next morning greeting.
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
Pressing Space perks them up. No sensors, wake word or AI calls are involved.

### Actuarius and mock handoff

Tap **Space** for Actuarius. **Tab** cycles the next turn through Actuarius,
Inbox and Planner. A specialist selection lasts for **one** submission.
The screen identifies the current bot; the window title previews the next one.
The inner arc is synthetic turn progress, not the progress of a real job.

**V** selects a one-turn demonstration: Vox → phone → PC → Visus preview.
The mock destination receives a local ticket, not a transcript. Non-local
routes suppress Vox reply audio and expression hints. There is no device
pairing, real handoff, message delivery or TV playback. See
[the simulator boundary](docs/setup.md#boundaries).

### Local controls

| Key | Action |
| --- | --- |
| T / C | Add a 30-second timer / clear the selected countdown |
| Right arrow | Select the next running timer; the first digit identifies the slot |
| P | Start a 25-minute focus session followed by a 5-minute break |
| K | Cycle eyes, digital clock, analog clock, and guided breathing (4 s in / 6 s out) |
| Enter | Preview or dismiss the animated visual alarm |
| I | Toggle simulated internet availability independently of the mock link |
| N / Z | Send a test notification / toggle Do Not Disturb |
| Q | Toggle additional quiet mode; automatic quiet hours are 22:00–07:00 local time |
| A | Cycle simulated ambient light through dim, medium and bright |
| H | Cycle sample weather: sun, clouds, rain, off |
| Y | Toggle synthetic music beats at 120 BPM |

Use the idle eyes view for the countdown, weather and beat animation.
Up to four countdowns run together. Their progress and reminders continue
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

## Licensing

No project license has been selected. Do not assume that public access grants
redistribution rights. The reference models and render under
`hardware/electronics/` require separate provenance and license verification.
