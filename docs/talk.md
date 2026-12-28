# Virtual Vox · voice conversation

**Owner-operated Linux preview.** Unlike `virtual-vox` and the private
display trial, this app can open the real default microphone and play
real sound. Use it alone in a quiet room. It cannot tell who spoke or
distinguish a nearby voice, a recording or a TV from you. Do not use
it for secrets. It does not listen on startup.
The normal launcher does **not** prevent another app from listening.
Stop other listeners first. The [shared handler check](#same-pc-handler-fixture)
is a developer test, not a desktop feature.

**Before consent, check the system default input.** In both open and
narrow modes, Vox requests the default input each time listening starts.
It closes the mic between turns. If the default changes, the next turn
can use a different input without asking again. Vox does not pin a
physical microphone. **Stop with X before changing inputs.** O and P
control playback only.

## First run

From the Vox checkout, run **`bash talk.sh --check-conversation`**.
No display is needed. If setup is incomplete, it lists the missing
prerequisites together without starting the desktop, Relay or speech
engine. It prints example paths, not your settings. Run `bash talk.sh`
without arguments to see the modes without starting anything.

Use an existing, trusted Relay checkout with its scoped
`speech/session.sh` and a matching debug binary, and a local
**multilingual** whisper.cpp model. The checked example uses Small,
not the English-only variant. Keep weights and account data out of
both project trees. Nothing downloads or signs in for you.

On NixOS the [allowlisted development shell](nix.md) has a separate
`talk` target. In the Vox checkout, with dependencies available:

```bash
src=$(bash nix/export.sh) || exit 1
nix develop "path:$src#talk"
```

On other Linux distributions use Bash, C++17, pkg-config, SDL2,
SDL2_ttf, whisper.cpp, eSpeak NG with German and English data,
libsamplerate, nlohmann/json, Python 3 and fontconfig with a sans font.
The launcher and desktop need Linux `CLOCK_BOOTTIME`. Rebuild the desktop
with the matching launcher after updating. From a private terminal:

```bash
export VOX_RELAY_ROOT=/absolute/path/to/atrium-relay
export VOX_WHISPER_MODEL=/absolute/path/to/ggml-small.bin
bash build.sh talk
bash talk.sh --check-conversation
```

Once the prerequisites are present, the terminal shows two steps:

1. **Checking Vox, font and local speech assets.** Relay has not started.
   The desktop compatibility check and the model/voice check each allow
   30 seconds. Font lookup allows 5 seconds.
2. **Waiting for offline Relay.** The local checks passed. Vox allows
   up to 90 seconds for Relay to answer, then closes the test session.

If either step fails, the terminal names the step and suggests what to
check. There is no automatic retry or launch.

**Offline preflight passed** means the check loaded the font, local
multilingual model and voice data, verified the desktop executable and
received the exact open-topic **offline** Relay handshake. It closes the
disposable pipes without sending a turn. No window, microphone, playback,
inference or account access. This does not verify physical devices,
live authorization or answer quality. It is not consent for a later run.

**To start a separate conversation**, use a private graphical terminal
with the same settings. Run `bash talk.sh --conversation-offline` for
test replies with the **real microphone** after consent. For live answers
see [Optional ChatGPT](#optional-chatgpt). The shorter `--offline` and
`--chatgpt` flags select the earlier narrow modes, not open conversation.

If Vox is out of date, rebuild with `bash build.sh talk`. If Relay
doesn't confirm the requested mode, check that `VOX_RELAY_ROOT` selects
the intended checkout and its `speech/session.sh` supports
`--conversation-offline`. Rebuild that matching Relay checkout with
`cargo build --locked` in its development environment. An older runner
and a newer executable are not interchangeable. There is no automatic
retry, sign-in or fallback to another mode.

## Open conversation · one explicit session

This is **not ambient hands-free listening**. Use it alone and stop if
someone enters. After Begin, you can speak German or English on any
topic and follow up without another Start, confirmation or wake word.
Recognition mistakes, bystanders and media can become apparently valid
questions. Never say secrets. Audio stays local. Final text travels to
local Relay over a private pipe; only eligible text and up to 12 prior
successful exchanges from this session can reach the selected responder.
Offline Relay uses a synthetic responder, not a live model.

**Review each change before the next press.** Wait for the new language,
speaker name or permission to appear. A key or click started too early
can be ignored. Release it, check the current setting, then press again
only if you still want the change. Holding Enter won't start the session
when consent appears.

1. Choose **DE / EN** with Tab. Leave output as text, or explicitly
   choose a named speaker with **O** and separately enable public
   speech with **P**. [Check the name](#check-the-speaker-before-enabling-speech)
   before you allow speech. No output is selected for you.
2. Read the session disclosure. Press **N** to allow microphone and
   transcript sharing, then **Enter** to begin. The old **C** consent
   cannot start this mode. Changing language clears conversation
   consent. Losing focus during setup clears it and speech permission.
3. Wait for **Listening** or **Vox hört zu**, then ask e.g. *Why is the sky blue?*
   Pause about 800 ms. When Listening returns, try *Explain that more
   simply.* In German: *Wie entsteht ein Polarlicht?* then *Und wie
   ist das auf anderen Planeten?* Offline answers show context rather
   than teaching the subject. Topic selection is open, but not every
   utterance is eligible. Local Relay checks question, request and
   follow-up forms.

   **Nothing sent this time** / **Diesmal nichts gesendet** means
   Vox did not send this attempt to Relay. **PREVIOUS** / **VORHER**
   marks earlier text; it is still scrollable. The notice stays until
   the next recognition starts or the session ends. Wait for **Listening** or **Vox hört zu**,
   then ask the whole question again, not just the missing word.

   An unclear utterance, acknowledgement or other addressee can be
   ignored without a provider call or speech. The **VOX / Tip** or
   **VOX / Hinweis** card stays visible when Listening resumes. It is
   local text only. An acknowledgement needs no further action. If you
   meant to ask something, name the subject and repeat the full question.
   The hint clears when the next utterance enters recognition or the
   session ends. It does not erase earlier turns or extend the session.
   If the **YOU** or **DU** transcript shows a different question, the reply
   may be about that question instead. Wait for **Listening** or **Vox hört zu**, then
   restate your whole question, including the subject. If you want
   to leave the previous conversation behind, stop and start a fresh
   session instead. Nothing is automatically corrected or resubmitted.
4. **X** stops, **M** mutes and ends, **Esc** exits. No spoken approval,
   tools or voice barge-in. Stopping cannot recall already shared text.
   Only a new launch and fresh opt-in can start another conversation.

**Freies Gespräch auf Deutsch.** Prüfe zuerst den Standardeingang des
Systems. Vox nutzt ihn bei jedem neuen Zuhören. Er kann sich von Frage
zu Frage ändern, ohne dass Vox erneut nachfragt. **Vor dem Wechsel mit X
stoppen.** O und P regeln nur die Ausgabe. Mit **N** erlaubst du das
Zuhören und die Textweitergabe. **Enter** startet das Gespräch. Sprich erst, wenn
**Vox hört zu** angezeigt wird. Eine Pause sendet den erkannten Text.
Bei **Lokale Erkennung**, **Warte auf Relay** und während der Antwort
ist das Mikrofon aus. Warte für die nächste Frage erneut auf **Vox hört zu**.
Du brauchst kein Weckwort. Bei **Diesmal nichts gesendet** stelle die
ganze Frage noch einmal. **X** beendet die Sitzung, holt aber bereits
gesendeten Text nicht zurück.

**Reading long turns.** Use **Up/Down** for the reply and **Shift+Up/Down**
for your transcript, or use the wheel over the card you want to read.
Each card shows its controls and position marker only when the text
overflows. The positions are independent. Both reset to the top when
a new transcript is submitted, even if the words are identical. Scrolling
does not pause listening, extend the session or send anything.

The local mic closes during recognition, the reply and playback. It
reopens only after the settling guard and a fresh listening indication.
After a spoken reply, the 500 ms pause starts when Vox has observed
that SDL's playback queue is empty. This does not confirm that the
driver or speaker has finished playing. The pause does not extend
the session.

The 30-second budget starts at Relay readiness and renews from an
admitted turn, not from answer completion or ignored speech. Processing
and playback count. Hard limits: five minutes and 30 local submissions.

**Inputs left** / **Eingaben übrig** counts how many more transcripts
Vox can submit to Relay in this session. Empty or invalid recognition
withheld locally costs nothing. A submission counts even if Relay
ignores it. This is not a reply count, an account quota or confirmation
of delivery. The counter shows **0** while the last submission is still
pending. Vox can finish that turn but won't listen again. The counter
disappears when the session ends.

In all desktop voice modes the 12-second recognition deadline starts
when Vox starts the decode, not when it reads the result. A late result
ends the session without retry, even if the worker finished in time.
Before writing to Relay, Vox checks the earliest of that same deadline,
session expiry and the current frame's 120 ms freshness limit.

### What Stop can undo

**X** and **M** stop Vox locally. Neither waits for Relay, sends a
cancellation request, nor retries. Read the final notice:

- **No text sent to Relay:** Vox stopped before its first text submission.
  **Nothing sent this time** applies only to the latest attempt. Earlier
  text cannot be recalled.
- **Text sent to Relay:** Vox wrote the turn to its local pipe. If you
  stop while waiting, the outcome is unknown. A write does not prove
  that Relay read the text or that a provider saw or answered it.
- **Delivery unknown:** Vox could not confirm the write or lost the
  channel while waiting. Do not assume the turn was cancelled or unsent.
  If the notice says **New input (not shown)** / **Neue Eingabe (nicht
  angezeigt)**, it refers to a later attempt, not the visible cards.
  **PREVIOUS** / **VORHER** marks the earlier question and its answer
  or Relay's earlier decision to ignore it. You can still scroll them.
  Vox does not put the unconfirmed text on either card or retry it.

If the session expires, loses focus or stops because of a display change,
display stall or device removal, Vox shows the reason and mic-off status
above a separate sending notice. The same applies if the chosen output
is unavailable, the local voice fails to produce speech or playback is
interrupted. An output failure does not tell you whether Relay answered.
A reply still unread in the pipe counts as **outcome unknown**. Vox closes
without checking again. A reply already received stays on screen as text,
even if speech is withheld. Returning to the window does not restart the
session.

### Check the speaker before enabling speech

**P lets Vox read replies aloud. Others may hear private details.**
The local filter can miss sensitive information in a question or reply.
If you need privacy, keep the default **text only**.

**P erlaubt das Vorlesen. Andere können trotz Filter Privates hören.**
Wenn die Antwort vertraulich bleiben soll, bleib bei **Nur Text**.

In setup, press **O** to cycle through named outputs and text only.
Check the full-width name above the bottom buttons. For a long name,
Vox shows the **end** first so you can see which room or port it names.
When the arrows appear, use **Up/Down** or the wheel over the name to
review the rest. If you cannot tell which speaker it is, leave **P** off.

Every **O** clears public speech approval, not your separate microphone
and text permission. Identical names are skipped. If the list is empty
or unavailable when you press **O**, Vox clears the previous name and
stays text only. If the approved name is missing or ambiguous at Begin,
the session ends instead of trying a different output.

**If an output changes or reconnects after O or P, do not begin with the
old approval.** P applies to a name. The same name can now refer to a
different speaker. It does not prove you have headphones or a private
route. If the session is running, **stop with X first**. In setup, choose
again with **O**, check the actual output and press **P** again, or stay
**text only**.

**Wenn das Ausgabegerät nach O oder P wechselt oder sich neu verbindet,
starte nicht mit der alten Freigabe.** P gilt für einen Namen. Auch bei gleichem
Namen kann es ein anderer Lautsprecher sein. Läuft das Gespräch schon,
**stoppe es zuerst mit X**. Wähle vor dem Start mit **O** neu, prüfe die
tatsächliche Ausgabe und gib sie mit **P** erneut frei. Im Zweifel bleib
bei **Nur Text**.

### Setup event ordering

On the initial or invalidated setup view, Vox submits the frame, pumps
events and queues a marker. Setup actions need a fresh foreground frame
and must follow the marker. A click must **start** after it; a later
release is not enough. Stop, mute, exit and window events bypass this
gate. The boundary orders SDL events, not physical input, unobscured
pixels or proof that someone read the screen.

**Keep the full 960 × 640 canvas available.** Both conversation and
narrow setup require the client and renderer to agree, with an
unclipped, unscaled viewport starting at the client origin. Vox checks
this when accepting setup input and around frame submission. A resize
or loss of that mapping clears consent and permission to speak. Restore
the full window, wait for a fresh setup frame, then review and opt in
again. A retained output name is not permission. The original timeout
still applies. During listening or processing, losing the canvas ends
the session. Restoring it cannot restart that session. These checks do
not establish monitor placement or whether another window covers Vox.

Use a plain click for setup. Ctrl, Alt, GUI (Super) or Mode held at
either edge or pressed during a click cancels that setup gesture.
Release the keys and click again. Shift alone is not blocked. Stop,
mute and exit still work with these modifiers.

In an isolated renderer check with fictional devices and no speech,
the second key in **O → P**, **Tab → N** and **N → Enter** was blocked
in the same poll batch and when injected at the first background fill
of the changed frame. A fresh key after the post-submit event pump and
marker worked. Previously the during-paint key worked too. The check
observed permission flags and entry into Listening, not microphone use.

A separate private X check reproduced a quick Ctrl-click granting **N**,
starting an already approved session or enabling **P** after output
selection. SDL had already recorded the release when the desktop read
the press. Vox now checks both the ordered key events and SDL's current
state. The same bursts were blocked, including after repaint. An
injected resize retained the held-key veto. Separate injected SDL
sequences covered Ctrl, Alt, GUI and Mode. No text was submitted.
The [headless regression](../tests/talk_clock.cpp) supplies the two
modifier states independently and checks recovery and safety clicks.

Private X checks resized the actual non-resizable client to 360 × 320
(disclosure outside the client) and 960 × 500 (Begin and Stop outside).
Both sizes blocked setup in both modes. Queued Begin, shrink and restore,
and release of an earlier press did not revive approval. Separate tests
injected a bad viewport origin without a resize event. The checks used
inert devices, a simulated clock and an empty peer pipe.

## Earlier narrow modes

`bash talk.sh --offline` and `bash talk.sh --chatgpt` still use the
original narrow question rules. Neither command opts into open topics.
The launcher requires an exact matching readiness line; it never
retries with a broader or narrower session.

1. **Offline** means real local recognition and a real disposable Relay
   session with a synthetic Actuarius responder. It still uses your mic
   after opt-in. The reply demonstrates history, not actual weather.
2. Select **DE** or **EN** (Tab). Output starts as **text only**.
   For a non-private test, press **O** to cycle named outputs. Verify
   the device, then press **P** to allow public speech. O clears that
   permission, even when choosing another output. There is no automatic
   speaker selection or automatic fallback. For private replies stay
   text only: the app cannot verify headphones.
3. Read the disclosure. Click **Allow listening and text sharing** (C),
   then **Begin session** (Enter). Wait for the pink **Listening** label
   before speaking. One opt-in covers multiple utterances in this short
   session. Pause for about 800 ms to finish each utterance.
4. Try *Wie ist die Temperatur heute?* Wait for **Listening** again,
   then ask *Und morgen?* No repeated wake word or Start. In English,
   try *What is the weather today?* then *And tomorrow?* Relay decides
   locally whether a final transcript is eligible. Acknowledgements,
   unrelated or ambiguous input may be ignored. This is a conservative
   question and follow-up filter, not general speaker identification.
5. **X** stops, **M** mutes and ends, **Esc** exits. Ending closes
   capture, playback and the chat scope. It cannot retract text already
   sent. No automatic replay, restart or reconnect. Relaunch for a new
   conversation. The same independent scrolling controls apply here.

A session expires after 30 seconds from Relay readiness or the last
admitted question, including processing and playback, and at most
five minutes or 30 candidates. Ignored questions never buy extra
time. The mic is closed while decoding, waiting and speaking. This
is half-duplex: use Stop to interrupt playback, not voice. There is
a brief settling pause, not acoustic echo cancellation. A prolonged
display stall, focus loss or moving the window during a session ends it.

### Sleep and session expiry

**Stop before putting the computer to sleep.** Time asleep counts
toward the existing limits. Once a limit expires, Vox cannot resume
listening or restart a reply. Relaunch and opt in again. Vox asks the
driver to stop and clears its queue; audio already handed to a driver
may still be heard. It cannot retract submitted text either.

The local 90 s launch budget starts before spawning the scoped runner.
The 30 s setup budget includes the readiness line from its first
observed byte, desktop startup and model loading. Normal **awake**
review before that byte does not spend the setup budget. The launcher
compares elapsed boot and awake time to charge sleep even if the whole
line was buffered. Sleep **before** readiness can therefore shorten or
prevent startup. The final newline never resets the budget. This is a
local bound, not a timestamp from Relay: ordinary awake buffering before
first readability and external delays are not measured by Vox.

The launcher checks the desktop capability in every mode. Its private
fourth argument is `boot1:` followed by decimal boot-clock nanoseconds.
Untagged monotonic timestamps and mixed versions are refused. This does
not change the Relay readiness line, permissions or turn format.

## Optional ChatGPT

Only the owner should run `bash talk.sh --conversation-chatgpt` for
open topics, or `bash talk.sh --chatgpt` for the older scope. This requires
Relay's separately configured owner access. Relay asks for typed
confirmation on the private foreground terminal before the window
opens. Declining or timing out opens no listening session. The window
still requires its own consent and explicit Start.

Stopping closes the local devices and data pipes first. After the
window exits the launcher allows Relay up to four seconds to finish
pending local cleanup on EOF. A stuck child then gets a termination
request and up to two more seconds before forced shutdown. This does
not extend listening or authorize another turn.

**Eligible final text and session context go to OpenAI in this mode.**
The on-device speech detector and local CPU recognizer can make mistakes.
Vox sends final text that passes its local checks by private pipe to
local Relay for eligibility review. Vox sends no audio to Relay or the
provider, saves no recordings, does not receive account credentials and
exposes no tools or spoken approvals. No permanent service is started.
In-memory buffers are not a secure-erasure guarantee.

Speech is local eSpeak NG, not a cloud voice. Very long, sensitive-looking
or unsupported answers stay text only and end speech permission. Local
filters do not guarantee privacy. OS audio routing can change outside
Vox; check the actual output before enabling public speech. If Vox
detects loss of the selected output, it ends the session instead of
choosing another speaker. This does not pin the input: Vox requests
the system default again when listening resumes.

## Synthetic checks only

The headless `python3 -IB tests/talk_launch_check.py` requires Linux
namespace support as below, Python 3.12+ and fontconfig. It uses
disposable stand-ins for the UI and runner. Delayed children check that
each progress line is already visible when their work begins. Other
cases cover stale builds, wrong readiness, local speech failure,
failed cleanup, a delayed exit and a child ignoring termination.
It never starts a display or loads a model.

The [clock regression](../tests/talk_clock.cpp) uses fake time, speech
and SDL operations with real anonymous pipes. Run in an isolated Linux
test environment with the talk development headers and GNU linker:

```bash
mkdir -p build
c++ -std=c++17 -O2 -pthread -DVOX_GGML_LIBDIR='""' \
  $(pkg-config --cflags whisper espeak-ng samplerate nlohmann_json sdl2) \
  tests/talk_clock.cpp -Wl,--wrap=clock_gettime -Wl,--wrap=getrandom \
  -Wl,--wrap=read -o build/talk-clock
./build/talk-clock </dev/null >/dev/null
```

In the old steady-clock path, a modeled 31 s sleep and delayed EOF
allowed a new open, callback, rearm or playback. Even immediate EOF
could follow an already buffered reply. The regression contrasts
boot-only elapsed time, both clocks advancing and normal awake frames,
with and without immediate EOF. It checks staging **before** reading a
block, no receive on expiry, and waits inside operations. Expiry during
the first enqueue permits no second enqueue or unpause; the first
handoff already happened. Checks around calls cannot make them atomic.
No actual suspend, device, model, provider or driver drain is tested.

The spoken follow-up check delays the final empty-queue observation
by 0 or 60 ms on the fake clock. Previously the 60 ms wait counted
toward the pause, allowing Listening just 440 ms after the observation.
Both cases now stay in Quiet at +499 ms and enter Listening at +500 ms
with the mic still closed. The next simulated frame shows Listening
and opens the fake input. Stop, idle expiry and a stale frame still
prevent reopening.

With the same dependencies, a built offline Relay and the variables
above, use Xvfb, xdotool, ImageMagick 7 and the mandatory
[Linux display isolation](virtual.md#display-isolation). Never run
these tests using a shared /tmp or a host display:

```bash
bash build.sh talk-check
./build/local-voice "$VOX_WHISPER_MODEL"
bash tests/talk.sh
```

This separate binary replaces the microphone with generated PCM, forces
SDL dummy output and refuses provider mode. The test runs on a private
display and isolated loopback. It uses actual local CPU recognition,
not prefilled transcripts. It saves only synthetic window previews in
`build/`. This is not a physical microphone, audibility or provider test.

### Same-PC handler fixture

Linux L1 exercises the shared C++ session path used by every desktop
microphone mode. After consent, Begin must win one nonblocking exclusive
`flock` before binding output or arming capture. A fresh Listening frame
is still required. The fixture reaches `Sound::listen` but links a fake
SDL open, not SDL, a microphone, recognition or a provider. The shipping
path uses `Independent`: **no shared claim** and no test settings.

Run from the checkout with the talk development headers, util-linux
and Linux user namespaces. Do not run the probe directly. The Python
supervisor requires its own PID namespace and private procfs, creates
a fresh private tmpfs and drops capabilities before provisioning.

```bash
mkdir -p build
c++ -std=c++17 -O2 -pthread -DVOX_GGML_LIBDIR='""' \
  $(pkg-config --cflags whisper espeak-ng samplerate nlohmann_json sdl2) \
  tests/voice_claim.cpp -o build/voice-claim
python3 -IB tests/voice_claim.py
```

Only the fixture supervisor supplies the expected directory and file
device/inode pairs. It pins a private user-owned 0700 runtime directory
and an empty, single-link 0600 regular file named `atrium-voice.lock`.
Each contender checks both identities, opens its **own** description of
the pinned regular file, and checks again around acquisition and while
active. No client creates, replaces, truncates, unlinks or explicitly
unlocks it. Busy, missing, changed or invalid means stop, never wait,
retry or automatically resume. Stop closes devices and retires the
channel immediately. Cancelled work must finish and its result be
discarded before last close, even if the UI exits during cleanup.

The joint Node/Vox check used an earlier synchronous-cancellation probe.
Both orders excluded the second handler. A surviving Node effect child
kept Vox out after its parent died; an unrelated exec did not. The later
Vox-only checks cover a surviving desktop, replaced identities and
delayed synthetic workers, not actual speech engines or a second joint
run. This tests cooperative exclusion on one trusted inode, not other
users, independent filesystem views, uncooperative apps, physical
devices or handoff. No trusted deployment mechanism for that identity
has been selected. A lock is not consent or a choice of audio destination.

### Recognition deadline checks

The [headless supervisor above](#same-pc-handler-fixture) also exercises
the session with a fake clock, worker and peer. A 7 s result can still
pass. A result ready at 11,999 ms passes at that instant but not when
collected at 12,000 or 12,001 ms. Stop wins. The peer checks the supplied
deadline and call count, not the pipe write.

A separate disposable check used the real async wrapper and
`Channel::submit` with a fake recognizer, clock and anonymous pipes.
When request preparation reached the decode, display or earlier idle
deadline, the pipe received zero bytes; timely controls wrote one line.
This is a last local check, not an atomic timing guarantee or evidence
of Relay acceptance.

### Owner binary under isolation

After building **both** `talk` and `talk-check`, run
`bash tests/talk.sh --owner`. This check requires Linux with the SDL
disk backend (tested with the SDL2 compatibility library over SDL3).
It invokes unmodified copies of `talk.sh --offline` and the Python
launcher. A temporary shim selects private X11 and SDL virtual audio,
then executes the actual `build/vox-talk`. The check verifies the
running executable, not just its window title. Two generated English
questions in anonymous memory pass through SDL's capture callback.
Synthesized output drains to a silent FIFO that checks for nonzero
samples. No recording is retained. The test also checks missing input
and output guidance, model startup failure and the readiness timeout
branch (simulated expiry, not a 90-second wait). Never bypass the
isolation wrapper if a dependency is unavailable.

For the distinct open-topic path use `bash tests/talk.sh --conversation`.
This needs a matching Relay build with `--conversation-offline`.
The original owner executable and launcher run on the same isolated
virtual devices. The check rejects crossed readiness lines, attempts
the old consent key and a language change before granting the new
scope, then drives generated DE and EN speech through local recognition,
the scoped offline responder and silent playback. Both runs begin with
an acknowledgement. The check compares the hint pixels during the pause
and after Listening resumes with a scroll key, verifies no speech, then
checks that the hint disappears during the next decode. Inspect the synthetic
follow-up previews for the previous question: nonzero samples alone
do not establish conversational continuity. No live provider is used.
The separate `bash tests/talk.sh --conversation-idle` check supplies
an acknowledgement followed by generated silence, waits for the real
idle deadline and verifies that the closed window cannot restart.

`bash tests/talk.sh --conversation-scroll` repeats a long generated
question in each language through the owner binary. It substitutes a
disposable text-only peer with a fixed 20-line reply because offline
Relay returns only short excerpts. The check compares overlapping
transcript pixels, wheel and keyboard routing, independent reply position,
the lower bound and both positions after a repeat. Inspect the synthetic
`build/owner-scroll-*` previews for the first and last lines. This checks
the UI, not transcription accuracy or Relay integration.

### Reading a long reply

The desktop keeps at most one rendered reply texture per canvas, without
copying the reply string. Scrolling moves the view over the same pixels.
Stop leaves the current answer readable. A successful new submission
discards the texture before the next answer arrives; an unconfirmed
write leaves the previous card intact. Renderer resets and teardown also
release it. Above 2,097,152 pixels the answer is drawn normally each frame.
This cap limits retained pixels, not the initial rendering cost or peak memory.

An isolated software-renderer comparison used fictional text, inert
speech and anonymous pipes. After Stop, each sample covered 58 steady
frames after 10 warm-up frames, twice per answer and build. For an
8,192-byte numbered guide (520 × 3,675 pixels), process CPU fell from
53.3–53.5% of one core to 3.2–3.4% and refresh rose from about 14 to
30 frames/s. The 67-byte control stayed near 3% and 30 frames/s.
All 61 sampled long-answer views matched pixel for pixel, including
the scroll indicator. These are local synthetic results, not a guarantee
for other fonts, systems or live conversations.

### Presentation and Stop timing

Three isolated, text-only runs used a temporary instrumented build,
the scroll check's disposable peer, generated EN/DE input and four-thread
Small CPU recognition. No added load or CPU affinity changes. The two
completed decodes averaged 2.52 and 3.57 process CPU cores. This was
ordinary scheduling contention, not a controlled load level.

Intervals below start just after SDL presentation and event pumping
and end at the next such check. They include the transition out of
the named state. These are app measurements, not physical scanout.

| Starting state | Intervals | Longest gap |
| --- | ---: | ---: |
| Listening on the first turn | 1,759 | 26.95 ms |
| Listening with long transcript and reply | 933 | 26.79 ms |
| Decoding without previous long text | 843 | 39.75 ms |
| Decoding with long text until Stop | 17 | 14.87 ms |

No 120 ms cutoff fired. The longest gap included about 26 ms runnable
but waiting for CPU. From launching the synthetic X key command to
presenting Closed took 7.79 ms during listening and 3.46–3.97 ms during
decoding. This measures local Stop, not worker teardown or audible output.

The earlier **Display not current** shutdown was an app safeguard.
A separate window-title query timeout was a test-driver failure, not
proof that the app stalled. Here all 433 title queries returned within
47 ms. The disposable peer passed readiness; this cannot diagnose a
different runner or an earlier startup failure. These samples do not
rule out intermittent stalls or justify changing the guard.

### Mid-question cutoff

**Current limitation, not a timing target.** After speech starts,
[Endpoint](../sim/local_voice.hpp) finishes on the 40th consecutive
20 ms block classified as quiet. [The session](../sim/talk_session.hpp)
closes the mic and clears staged input before decoding. It cannot append
a later word to that first buffer. Silence alone does not start a turn.

Headless regression: after `bash build.sh talk-check`, run
`./build/local-voice --endpoint`. It uses generated German and English
prefixes and final words trimmed to active blocks, no model or device.
At 39 quiet blocks it checks that the final word matches the uninterrupted
control after the filter settles. At 40 the entire first decoder input
matches stopping after the prefix. It does not assert recognition text.

In the original separate measurement, each question was synthesized
once at 155 words/minute. Silence was inserted before the last word
and fed through 512-sample callback chunks. First decoder buffer lengths:

| Synthetic question | Uninterrupted | 780 ms quiet | 800 or 820 ms quiet | Stop at prefix |
| --- | ---: | ---: | ---: | ---: |
| Warum ist der Himmel … blau? | 2,300 ms | 3,060 ms | 1,920 ms | 1,920 ms |
| Why is the sky … blue? | 2,040 ms | 2,820 ms | 1,640 ms | 1,640 ms |

German already had one quiet block at the join, so the inserted silence
was 20 ms shorter than the detected gap. Both longer gaps gave exactly
the prefix-only samples. Multilingual Small heard *Why is the sky-* and
*Mal um das Nächte himmel.* in those truncated buffers. English was
correct with no gap and at 780 ms; German was wrong even without a gap.

Separately, offline Relay admitted the literal prefixes *Why is the sky*
and *Warum ist der Himmel* as first turns. Those are **not** the measured
transcripts. A partial question can pass admission; deciding whether the
speaker has finished is different from deciding whom they addressed or
what they intended.

#### One longer pause compared

**Do not extend the threshold.** Waiting two more blocks retained four
more intended endings but also joined four more unrelated sentences.
This tests the first clip only, not whether words were permanently lost,
recognized or recovered on a later turn.

Headless recipe at `acd0b93`: initialize [synthetic speech](../tests/synthetic_speech.hpp)
once (seed 123). Use [phrase()](../tests/local_voice.cpp) at 155 words/minute
for each string separately, in this order. Lengths after trimming to
active blocks are in 20 ms units (320 samples at 16 kHz):

| Language | Prefix | Intended ending | Separate utterance |
| --- | --- | --- | --- |
| DE | Warum ist der Himmel (56) | blau? (18) | Das ist mein Buch. (45) |
| EN | Why is the sky (48) | blue? (19) | That is my book. (43) |

Feed 10 zero blocks, prefix, gap, suffix and 45 zero blocks through a
fake mic callback, one block per 20 ms tick. Compare fresh `SessionCore`
instances on identical input: current `Endpoint` versus a temporary copy
changing only the quiet threshold from 40 to 42. Intercept the first
decoder input. A continuous [Activity16](../firmware/audio/activity16.hpp)
pass checked the exact quiet count and activity on the first resumed
block. Each clip matched the filtered reference up to its cut.

First endpoint in ms from stream start, **40 / 42**. These are sample
times, not wall-clock response latency.

| Input after prefix | DE | EN |
| --- | ---: | ---: |
| Silence only (ambiguous fragment) | 2120 / 2160 | 1960 / 2000 |
| Ending without gap (complete question) | 2480 / 2520 | 2340 / 2380 |
| Ending after 780 ms | 3260 / 3300 | 3120 / 3160 |
| Ending after 800 ms | 2120 / 3320 | 1960 / 3180 |
| Ending after 820 ms | 2120 / 3340 | 1960 / 3200 |
| Separate utterance after 780 ms | 3800 / 3840 | 3600 / 3640 |
| Separate utterance after 800 ms | 2120 / 3860 | 1960 / 3660 |
| Separate utterance after 820 ms | 2120 / 3880 | 1960 / 3680 |

For the three gaps in both languages, first-clip omissions fell from
4/6 to 0/6; false joins rose from 2/6 to 6/6. Both rules joined both
kinds at 780 ms. Complete questions cost 40 ms more. At 800 ms, labelling
the **same** final word as another speaker instead changed neither
output. The labels describe the intended outcome, not detector inputs.

The fake decoder kept the earlier baseline deadline. Idle expiry blocked
completion. Stop and mute share a handler; the harness called it after
39 quiet blocks for current and 40 for the alternative, not a matched pair.
No STT, Relay or device ran. The comparator was disposable; no binary
or PCM hashes were retained. This recipe is not a frozen audio fixture.

#### What Vox knows before sending

1. [At the cut](../sim/talk_session.hpp), activity followed by 40 quiet
   blocks ends both a hesitation and a finished question. Vox closes
   the mic and clears staged input. Neither the selected language nor
   the previous cards establish who spoke or whether more was coming.
2. [Local recognition](../sim/local_voice.hpp) returns trimmed text, not
   word timings, confidence or a completion decision. A trailing hyphen
   like *Why is the sky-* can suggest a cut; the truncated German example
   above even ends with a period. Neither punctuation nor a plausible
   sentence proves completeness. Empty text, over 2,048 bytes, control
   characters or any of `[]<>` trigger a local pause, not a cutoff
   diagnosis. The local notice stays through the 500 ms pause and
   subsequent Listening without replacing the transcript or extending
   the session. It is never spoken or sent as a message.
3. [Submission](../sim/talk_pipe.hpp) sends the text to local Relay
   **before** Vox updates the transcript. It is not a preview. Relay
   checks the current message against its conversation context before
   any live provider request. Vox receives a terminal result, not a
   pre-send assessment. The [ignored-turn tip](../sim/talk.cpp) means
   Relay already received the text. Withholding *speech output* is
   later still: a reply already exists.

For a locally withheld attempt, use **Listening** or **Vox hört zu** to
ask a fresh, self-contained question within the original session. Vox
does not append later speech, retry the old text or wait longer. Stop
or expiry requires a new launch and consent.

The [headless session check](../tests/voice_claim.cpp) uses a mock
recognizer and peer. After a successful exchange it exercises empty and
invalid results, Relay ignore, another empty result and Stop or expiry.
Only the successful and ignored turns reach the peer. Separately, a
disposable private-display check used the desktop renderer and pipes
with generated input and mocked recognition and replies. Before the
change the rearmed cards and notice matched the last success pixel for
pixel. Afterward the DE/EN labels and notice changed while the prior
text pixels and scrolling remained intact. No model or audio device ran.

Separate guarded DE/EN checks compared the rendered Stop notices with
the actual pipe traffic. Before the change the same notice appeared
during decoding (zero submissions) and while waiting (one). Checked
both cases, loss after write, a closed reader, Stop after a reply and
Stop during a later decode or after a locally withheld attempt. The
mock peer saw no extra message. The headless check also leaves a reply
ready at Stop and verifies Vox never polls for it or restarts.

The two-turn check compares a confirmed and an unconfirmed second
write after either an answer or an ignore. A disposable DE/EN desktop
check closed the pipe reader before the write. It verified the first
failure notice, previous-card labels, preserved scroll positions and
the new-input warning. A successful write instead replaced the cards
and reset scrolling. These checks used fictional text, not live Relay.

### Generated German recognition miss

The generated examples are not an accuracy benchmark. A separate
headless investigation used the fixed German pair *Warum ist der Himmel
blau?* and *Erkläre das bitte einfacher.* from Relay's offline tests.
With eSpeak NG at 155 words/minute, the owner test's 44.1 kHz virtual
input, the SDL callback and multilingual Small, Vox heard a different
question and then an unrelated statement. Relay answered the first and
ignored the second. These are synthetic inputs, not recordings.

* **Endpoint:** 2,300 and 2,460 ms reached the decoder. Both trimmed
  180 ms of leading digital silence. Keeping that silence, omitting
  the high-pass filter, or doing both did not fix either utterance.
* **Recognition:** neither four-beam decoding nor a timed single segment
  recovered the pair. Both retained the original aurora and English sky
  examples, but changing the recognition defaults was not justified.
* **Existing German prompt:** in one paired check, each post-callback
  endpoint buffer went to both the desktop baseline and the unchanged
  [experimental option](pipeline.md#german-recognition-check). Word
  edits fell from 4 to 1 on the sky question and 4 to 3 on the follow-up.
  Neither became exact. Both aurora turns stayed exact. The 1.2-second
  *Danke.* also stayed exact, but was below the two-second prompt
  threshold. Across five clips: 8/21 → 4/21 word edits, still 3/5 exact.
  This compared transcription only, not Relay decisions or answer quality.
  The desktop keeps the baseline.
* **Context:** the offline Relay runner accepted the correct German pair
  in order. It rejected the follow-up in isolation and after an ignored
  candidate. A fresh direct question worked without restarting. Losing
  implicit follow-up eligibility does not erase prior successful history.

The investigation checked session state, not rendered pixels or physical
audio. A separate earlier display stall stopped the app during recognition;
the 120 ms presentation requirement still applies.

### Where to look if startup fails

Before a window opens, the terminal distinguishes missing files, display
or font problems, Relay readiness and local speech initialization.
**Relay ready** means the scoped process answered, not that the
microphone is on. The 30-second budget includes model loading. After
launch the footer explains input and playback failures. No output
selection means text only. If the selected device cannot open, the
session ends instead of switching speakers. Diagnostics do not quote
child errors, filesystem paths, transcript text or device names.
