# Atrium-Vox

Offline, board-independent C++17 firmware core and desktop simulator. No ESP
target, network, microphone or board speaker driver. The enclosure is complete;
its electrical configuration still needs verification.

![Vox reactions, listening, focus timer, weather, bedtime and morning](docs/vox.gif)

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

The topic selector is a simulator fixture, not a classifier or a live AI.
Only processing and speaking take expression hints. The listening ring,
dot and status label are local. No transcripts appear on the screen.
Press **R** before the next turn to request a visual reaction without audio.

### Local controls

| Key | Action |
| --- | --- |
| T / C | Start a 30-second timer / clear the current countdown |
| P | Start a 25-minute focus session followed by a 5-minute break |
| N / Z | Send a test notification / toggle Do Not Disturb |
| Q | Toggle additional quiet mode; automatic quiet hours are 22:00–07:00 local time |
| A | Cycle simulated ambient light through dim, medium and bright |
| H | Cycle sample weather: sun, clouds, rain, off |
| Y | Toggle synthetic music beats at 120 BPM |

Use the idle eyes view for the countdown, weather and beat animation.
The timer replaces any previous countdown. Its progress ring and reminders
continue on local time without waking a dark display. Do Not Disturb drops
ordinary notification pulses, not deliberate timers. Nothing fetches real
weather, calendar, music or notifications. The briefing is fictional.

- [Build, tests and integration boundary](docs/setup.md)
- [Hardware evidence and open questions](hardware/BOM.md)
- [Unassigned pin table](docs/wiring.md)
- [Hardware bring-up gates](docs/bring-up.md)
