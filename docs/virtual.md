# Virtual Vox desktop demo

Use a C++17 compiler, Bash and pkg-config with SDL2 (2.0.12 or later), eSpeak NG,
libsamplerate, nlohmann/json and Mbed TLS (mbedcrypto). The
[Linux developer shell](nix.md) describes the same dependencies.
From the repository root:

```sh
bash build.sh virtual
./build/virtual-vox
```

For Nix, follow the [allowlisted export and virtual target](nix.md).
Do not pass the full checkout to Nix.

The build checks for a compiler, pkg-config and the development modules
before compiling. If a module is reported missing, check the development
environment and its pkg-config search path. The eSpeak NG runtime also
needs its German and English voice data. All three Virtual Vox programs
check both voices at startup. If that check fails, verify that the
runtime and its language data come from the same environment. No model
download is needed.
Use `./build/virtual-vox --help` or `-h` for a display-free guide to
sample modes, keyboard controls, output choices and reconnect.
If the initial sample cannot be generated, check eSpeak NG and
libsamplerate. If **Sample failed** appears while choosing a demo, the
previous view stays visible. **Unavailable** (or **Muted**) and **Start
off** mean the old question cannot run. Choose Single, Guided or Silence
again and wait for it to appear before starting. A successful selection
does not unmute the demo or restore a held speaker. **Reply audio failed** means
the final text is still available but no reply reached either dummy sink.
There is no automatic retry.

The fixed speech fixtures require finite resampler output and at least
one nonzero PCM16 sample. The output count must match the input duration
at the target rate to within one sample before padding the last block.
These checks can catch empty or truncated conversions, not missing words,
inaudible speech or a wrong transcript. They do not classify ambient audio.

If the SDL display is unavailable, run the demo in a graphical desktop
session. For a terminal-only controller check, use `./build/virtual-test`.

The build first runs a deterministic controller test. The desktop opens
idle. It does not open a sound device. All audio is synthetic, stays in
memory and goes to dummy sinks. The questions and answers are prepared;
this is neither speech recognition nor an actual assistant.

Click **DE** or **EN**, choose an output, then click **Start one turn**.
Wait for the new selection to appear first. Enter or a Start press in
the same input batch as a mode, language, route or mute change cannot
opt in using the previous frame.

**Recovery** (B) opens a separate, silent illustration when no turn
is active or pending. Choose **Change ending** to cycle through Recovered,
Interrupted, Cancelled and Failed. Use **Next** twice to see a provisional
German draft disappear on connection loss, then the saved result for the
same fictional request. Only Recovered has reply text. “Saved” describes
the example, not a local save. Nothing is sent, written or played.
From **Next**, Up moves focus to **Change ending** and Down moves to
**Back to demo**. Enter activates the outlined control. **Back to demo**
(B) restores your earlier view and output choices without starting
a turn. This is a fixed illustration, not a connection test.

After settlement, **Clear View** (Delete) removes the displayed result,
not any chat history. Guided returns to its first question; the weather
comparison returns to Ambiguous. It keeps mute, privacy, the selected
output and any pending one-turn choice. It never starts another turn.
The bright output button shows the effective destination. **Stop** and
**Mute** are separate. **Private** allows only verified mock headphones
or text. A pink **Text held** message means that reconnecting alone will
not restore speech. Select an available output again to clear the hold.
To leave Private, wait until **Private on** is visible before pressing
P again or beginning a click. A second queued press cannot turn Private
back off before the new setting appears.

Moving the pointer or keyboard outline onto a route or privacy control
during a turn shows a warning at the bottom. Changing the route interrupts
the current sample. Silence never submits a chat. For other samples the
warning distinguishes stopping before submission, letting pending text
finish and keeping an already-final reply visible. The question is not
resubmitted and the reply does not move to the new speaker.

If you stop during a draft, **Wait for text** replaces Start until the
answer settles. **Text still pending** keeps the draft visible. **Reading
saved text** after reconnect removes the draft and reads the same request.
Neither restarts audio. An early Enter is discarded, not saved for later.

After a reply settles, its heading describes **that reply**, not the
highlighted choice for the next turn. **Final: Mock Vox** or **Final:
Mock headset** means at least one audio block reached that dummy sink,
even if interrupted later. **Final: No audio** means neither received
a block. The word “Final” refers to the text, not completed playback.
No actual sound is produced.

The prepared question is reusable. The generated reply clip is not:
the simulator releases it when playback ends or is stopped. Repeating
Single with a spoken output requires a new grant and new synthesis.
The controller tracks whether synthesis ran separately from whether a
dummy sink received any blocks. A stop before the first block can leave
**Final: No audio** even when synthesis ran. This is a buffer lifetime
check, not a guarantee of secure memory erasure.

Click **Vox once**, **Headphones once** or **Text once** for just the
next submission. The numbered buttons below set the ongoing preference.
The bright button shows the effective output, so a private or unavailable
choice can light up Text once instead. **Vox then Text** means the next
reply uses the Vox dummy sink, then returns to text if nothing changes.
**Vox then Held Text** means the ongoing speaker choice is still on
hold. The one-reply override does not clear it, even after reconnect.
**Private Text** means Private mode suppresses the selected speaker.
For example, **Headphones then Private Text** uses the mock headphones
once, then keeps the next reply silent while Private remains on.
Choosing Text explicitly still shows **Text** in either position.
The override stays pending through language or script changes and silent
examples. While that choice is pending you can also replace it by
selecting another output.

During Silence the one-shot hint describes a later submission, not
playback now. The panel says **Once stays pending**. When no override,
hold or privacy warning is shown, **No chat** distinguishes a scripted
ignore from a **Text only** question that still gets a reply. Neither
shows a playback meter.

To discard the pending choice without changing your preference, choose
**Undo once** while idle. The previous preference takes effect subject to
privacy and any existing hold. This does not start a turn. After submission
the choice is already consumed; use Stop to interrupt playback instead.
Shift-clicking a numbered button still selects it for one reply.
Releasing Shift before the pointer cannot make the change permanent.
Pressing Shift during a route click also limits it to one reply.
A display stall or resize discards an unfinished click. If you keep
Shift down and click again after the panel responds, the new choice
is still for one reply, even if you release Shift before the mouse.
Ctrl, Alt and Super combinations do not start a turn, unmute or change
the route. They can still stop or mute the simulation. These rules apply
to input delivered to the window, not shortcuts intercepted by the OS.
The controls are desktop-only; the round display has not changed.

**Single** is still the default. Choose **Guided**, then DE or EN for a
fictional two-part story. In English, start “Where is the blue kite?”
and wait for “It is by the lake.” The **Next** line previews “Who left
it there?” Nothing listens again automatically. Wait for this preview
before clicking **Start follow up**. An Enter queued while the first
answer settles cannot skip the preview. The prior answer
stays above the new draft and final. This is scripted context, not memory
or inference. Choose **Guided** again to reset, or **Single** to leave.
Changing language resets the story. These choices do not start a turn.
A failed, interrupted or unexpected first answer never enables the
scripted follow-up. Stopping only the audio is different: a matching
saved answer can still settle.

Try **Reconnect** during a draft. The saved answer returns without
speech. If you reconnect **before** submission, there is no reply to recover.
An unused one-turn choice becomes text only for the next submission,
even if the selected destination comes back. After the draft appears
that choice has already been consumed. The next explicit turn uses your
effective ongoing preference unless you make another choice.

If you stop a follow-up before submission, **Retry follow up** repeats
the question with a fresh opt-in and keeps the first answer visible.
**Clear View** resets the pair instead. Stop after submission does not
cancel the text. Each start
has its own request ID, even after an interrupted attempt.

**Silence** demonstrates when not to answer. Pick **Unrelated**,
**Thanks** or **Ambiguous**, choose DE or EN and press Start. The
generated sentence goes through the simulated listening indicator and
capture gate. A successful example ends at **Silent** with **0 submits**
and **0 replies played**, even with a speaker selected. A pending
one-reply choice is not spent. Switch to Single or Guided to leave.

These are scripted ignore decisions, not speaker recognition or a test of
how well a model understands people. The prepared phrases come from the
unchanged H1 examples `other-topic`, `closing` and `no-topic`. “And
tomorrow?” here has no previous topic. No classifier, transcript or
active chat is needed. Stop or mute before the decision does not count
as a successful ignore.
If you mute or reconnect after an Ambiguous result, the previous
comparison is no longer available. Start the sample again to compare it.

**Compare the same words with a topic:** finish **Silence → Ambiguous**,
then select **Try weather**. Start the mock weather question, wait for
the answer and start the follow-up. “And tomorrow?” (DE: “Und morgen?”)
now gets a scripted reply. The demo uses the identical generated source
samples as the silent example. Independent resynthesis was not byte-stable,
even with the same seed. The test compares every gated capture payload
in memory, not just the text or duration. No captured buffer or output is
replayed. Only the prepared scenario changes the decision. Changing
language here returns to Ambiguous for a fresh comparison.
Once both weather replies have settled, **Clear View** (Delete) goes
back to the same Ambiguous question. You must start it again before
**Try weather** becomes available. **Guided** starts the kite story
instead. Neither switch listens automatically.

| Keyboard alternative | Action |
| --- | --- |
| Enter or keypad Enter | Normally opt into **one** simulated turn. With keyboard navigation on, activate only the outlined control. |
| Right / Down, Left / Up | Browse enabled buttons forward or backward in reading order. Moving never starts a turn. |
| F6 | Toggle keyboard navigation. Leave it to restore direct Enter. |
| B | Open or close Recovery while idle. Direct Enter advances the illustration, not a turn. |
| Delete | Clear the settled view outside Recovery. |
| S / G | Select Single or reset Guided while idle. |
| Q, then U / T / A | Select Silence, then unrelated speech, thanks or an ambiguous question. |
| W | After Ambiguous finishes silently, prepare the weather comparison without starting it. |
| Tab | Switch between the German and English scenarios while idle. |
| X | Stop input or output. A submitted question can still get final text. |
| M | Toggle simulated mute. Unmuting does not start listening. |
| R | Simulate disconnect and reconnect. Recover pending text, not audio. |
| 1 / 2 / 3 | Choose local Vox, verified mock headphones or text. Add Shift for one submission only. |
| P | Toggle private mode: mock headphones or text only. |
| 9 | Toggle selected headphones offline or online. Reconnection alone does not restore speech. |
| Esc | Exit. Losing focus interrupts the simulation. |

Escape and window close discard later input in the same event batch.
Neither starts another sample or waits for a pending answer.

An underline marks selected buttons; the white outline is keyboard
focus. On the main screen the arrows cross Single, Guided, Silence
and Recovery before moving to the language choices. Enter on Recovery
opens the illustration; Back restores its outline on the main screen.
The first arrow during a turn focuses Stop. The outline must be
shown before Enter can select it. If the control disappears, the display
stalls or focus is lost, move again to choose a control. Enter cannot
silently revert to starting a turn. Recovery ignores underlying demo
shortcuts until you return. Finish a pending Mute click before opening
Recovery. A pending Unmute cannot carry over to another page.
If the idle panel or Recovery shows **Display stalled**, select a
control again after the window responds. A held press cannot start a
turn or advance a page on release. No action is retried automatically.

Try **P**, **2**, **Enter**. While the headphone level moves, press **9**
to interrupt. Press **9** again, then **Enter**. The next reply remains
text-only until you explicitly select an available speaker. A one-shot
override cannot clear the persistent hold. Leaving private mode does not
grant a new speaker. Preferences last for this process only.

## What runs

The SDL panel renders the same 240-pixel face and Vox state as the
simulator. Only after presenting a listening frame does the host confirm
the current epoch and feed the synthetic 16 kHz question. A stalled
indicator, Stop, mute, minimization or focus loss fails closed. After a
stall of 120 ms or more, wait for a fresh visible frame and start a new
turn. An old press cannot be completed on restore. A keyboard shortcut
also cancels an unfinished click, except for a pending Stop or a click
that still mutes. Releasing Start after keyboard Stop cannot opt in,
and releasing Mute after keyboard mute cannot unmute. Buffered mute can
silence the demo but cannot unmute it. Wait until **Unmute** appears
before pressing M again or beginning an Unmute click. A second press
queued against **Mute** cannot undo it. This is a simulator threshold,
not a hardware timing guarantee. The existing activity
gate and endpoint feed V1 capture into an in-memory fixture. A scripted
peer supplies the known transcript, not a local intent classifier. The
HF1 fixture admits one T1 submission; draft text is replaced by a final
snapshot. A separate playback grant drives V1 PCM through the existing
24-to-16 kHz converter. Local sample peaks animate the speaking eyes.
Private output moves only the headphone meter. No chat cancellation,
transfer or replay follows Stop. Changing speaker or privacy during a turn
interrupts it. This is a desktop simulation, not physical scanout proof.

The line under the face distinguishes **Stopped** from **Focus lost**,
**Display stalled**, **Local queue stopped**, **Grant expired** and
output changes. A queue stop identifies the stage that stopped a queued
local reply, not a diagnosis of a sound device. A fresh Start clears
the notice. It never resumes the previous audio.

## Clock boundaries

The grant starts **before** synchronous reply synthesis. The first
frame is delivered on the next checked host step, normally 20 ms later.
Previously an injected 75 ms synthesis delay made a new local block look
stale even though the presentation was still fresh. With separate steps
that delay consumes grant time but not queue time. A local block already
queued for 60 ms or more is still discarded; mock headphones normally
consume their block within the delivery step. Stop, mute and route loss
can interrupt before frame zero without losing the saved answer.

The desktop measures a 5 s candidate window from the endpoint and a
10 s playback window from the grant, not from the latest frame. Both
dummy sinks reject playback at equality and discard queued blocks.
The host test checks callbacks and driver ticks at 9999, 10000, 10001
and 13000 ms, including grants that open or expire at counter zero.
An unrelated callback cannot expire the current grant.

Unsigned elapsed time handles one boundary crossing **only when actual
elapsed time is less than a full 32-bit millisecond cycle**. A complete
cycle can look like no delay. The SDL presentation watchdog therefore
uses a separate host steady clock. This is not a suspend-time guarantee
or a way to compare remote clocks. HF1 fixture deadlines still use their
original zero origin; no wire format or product timeout is implied.

## Desktop rendering

The panel fits inside smaller usable desktops without enlarging the
simulated hardware. On an 800×480 virtual desktop it occupies 704×448.
When the usual margins would make the panel too small, it requests
550×350 if the reported usable area can fit it. A window manager may
still give it less room; the actual client area controls activation.
The host draws the complete panel before scaling, so neighboring letter
strokes stay connected. SDL maps pointer events to the original controls.

The window is resizable. Resize or change the display index and Vox
interrupts an active turn, clears unfinished clicks and requires a fresh
Start. Pending text may still finish. Below 550×350 the panel shows
the minimum size. Enlarge the window to restore the controls, or use
Escape to quit. Blank margins around the panel are not buttons.
Private X11 tests used actual window resizes; the display-switch check
used injected display indexes and usable bounds, not physical monitors.

On X11 the face and its status must fit inside the reported display
bounds. Moving them off screen stops the simulation even when keyboard
focus stays on the window. Move the panel back and start again. This
cannot detect another window covering it. The bounds check is X11-only:
other compositors may not expose global window coordinates. Neither a
visible window nor keyboard focus proves physical display scanout.

The simulator requests a software window framebuffer, waits up to 40 ms
between idle frames and wakes for input. Active turns retain 20 ms audio
steps. Hidden windows skip rendering entirely; pending text can still
settle. A window event wakes the hidden wait. Restoring a window still
requires a new visible presentation and a fresh action to start a turn.

On one private Xvfb desktop at 880×560, four-second intervals measured
30.0% of one core visible and 30.25% minimized before the change, then
3.75% and below the sampling resolution. Resident memory in that run
went from about 119 to 19 MiB. These are host observations, not device
or battery measurements. In a separate comparison, direct synthetic X11
keypress to title update took a median 14.1 ms before and 1.1 ms after
for Stop during playback (four samples each). This does not measure
sound or scanout latency. Subprocess-driven timings were much noisier.
The first action after restore, idle animation, Stop during playback
and input after a deliberate stall are checked separately.

## Independent tests

### Display isolation

Use the current shell launchers only. Older versions could replace
desktop X sockets: a network namespace separates abstract sockets,
but neither it, `-displayfd` nor TMPDIR isolates filesystem sockets or
lock files. Do not retry with a bare X server, root or weaker settings.

`tests/virtual-ui.sh`, `tests/relay-trial.sh` and `tests/talk.sh` require
Linux, Python 3.12+ with `os.unshare`, unprivileged user, mount and
network namespaces, private mount propagation and permission to mount
a fresh tmpfs over /tmp in the new namespace. The checkout, tools,
model and local Relay must be accessible outside /tmp. The common
[launcher](../tests/private_x.py) checks these boundaries before
starting Xvfb, drops capabilities, passes a clean environment and
permits only loopback. Direct client entry without the matching
namespace and display proof is refused.

With the normal virtual, virtual-trial and talk-check builds, the
[speech test variables](talk.md) and util-linux findmnt available,
`python3 -IB tests/private_x_check.py` runs the three launchers inside
a disposable outer sandbox. It checks synthetic filesystem and
abstract X0 listeners plus the lock, direct client denial and injected
isolation failures. Add `--denials` to skip starting any X server.

### One German turn through disposable offline Relay

This optional Linux test drives the **actual SDL window on a private
Xvfb display**. It does not open your desktop. Use the normal development
dependencies above, Xvfb, xdotool, ImageMagick 7, the isolation
requirements above and a trusted local
Relay checkout with its offline debug binary already built. From Vox:

```sh
bash build.sh virtual-trial
bash tests/relay-trial.sh /absolute/path/to/atrium-relay
```

The runner prints the name of a synthetic PNG in `build/`. Open that
file to see Listening, the first draft fragment and the saved answer
in order. All three are frames from the same synthetic window, not a
recording or a measure of response time. The trial is a separate executable, not
an option in the normal desktop. Do not run it directly or redirect
its pipes to files. If isolation is unavailable, stop rather than
running Relay in the host network namespace.

The runner presses Enter only after Ready. It checks an early Stop
leaves the temporary conversation empty. In a fresh window the runner
mutes the sample and tries both click and Enter. Neither starts a turn.
Unmuting still leaves history empty. Only a fresh click on **Start
one turn** runs the generated German question. After admission, one
bounded V1 capture goes to Relay's existing offline test harness. It
checks the PCM and uses the known transcript, **not recognition**.
Only Relay submits to a fresh fake-worker chat. Its disconnect helper
obtains the first delta and reads the saved result before returning
both. This is not live token streaming. No actual account or provider
is involved. Temporary server authorization stays out of the window.

The same window receives the projected draft and saved snapshot via
a separate nonblocking T1 pipe. No full history row, scripted reply,
reply synthesis or output device. The trial compares both displayed
text regions against the returned text and verifies the final against
the single saved row. Repeated Start and reconnect cannot submit again.
Wrong ID, premature EOF or expiry after eight seconds clears the draft
and closes the trial without retry. A missing reply does not establish
whether Relay saved a turn. These pipes are a single-use test adapter,
not a product transport or a change to either draft.

To see Stop after submission, run a separate disposable trial:

```sh
bash tests/relay-trial.sh /absolute/path/to/atrium-relay --stop-draft
```

The runner presses X after the first draft is visible but before
delivering the saved reply to that window. **Wait for text** means
the local turn stopped, not that Relay cancelled the chat. The final
frame keeps the saved answer. This tests a delayed return, not
interruption of a live model: the harness has already read the row.

Use `--lose-final` instead to cut the return pipe **after** the
disposable harness verifies the saved row. Vox cannot see that row:
it clears the unfinished draft and shows **Chat may have saved the
turn**. The preview ends with this warning rather than a saved reply.
Trying Start or reconnect again does not resubmit. This differs from
stopping during Listening, when nothing was sent.

### Standalone display checks

For a terminal-only run after building, use the same dummy video path
as the Linux package check:

```sh
./build/virtual-test
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy ./build/virtual-display
```

The second command checks rendered pixels without X11, a window manager
or a monitor. It defaults to dummy video when no video driver is set.
If video initialization fails, check whether SDL2 includes dummy video
and software rendering. A passing pixel check does not exercise real
window focus, keyboard or pointer input.

Run `bash tests/virtual-ui.sh` and `bash tests/virtual-ui.sh --small`
after building with Xvfb, xdotool and ImageMagick 7 installed.
Run one walkthrough at a time. A busy host can trigger the presentation
watchdog even on a private display. A failed pixel or title check reports
the test line and recognized state, phase and mock receipt, not the
contents of arbitrary titles. For example, **Stopped / Draft** means the
test observed an interruption before settlement, whereas **Complete /
Final / No audio** means the text settled without a dummy sink write.
List walkthroughs without opening a display: `bash tests/virtual-ui.sh --help`.
To run every walkthrough at one size, use `bash tests/virtual-ui.sh all`
or `bash tests/virtual-ui.sh --small all`. Allow several minutes. Each
case gets a fresh private display, and a failure stops the sequence.
Do not run the two commands concurrently. To investigate a failure,
use the named walkthrough at the same size; no retries are automatic.
For the guided walkthrough use `bash tests/virtual-ui.sh guided`
or `bash tests/virtual-ui.sh --small guided`.
Replace `guided` with `silence` to exercise all six silent examples.
Use `once` instead for pointer routing, keyboard undo and pending
click checks.
Use `navigation` for keyboard focus, activation and cancellation checks.
Use `context` for the ambiguous phrase and weather comparison.
Use `resize` for window size, pending gestures and letterbox margins.
Use `minimum` to check refusal one pixel below either minimum and
exercise the 550×350 controls, animated eyes and draft/final text.
Use `compact` for first launch on 560×364 (550×350 with `--small`),
or `tiny` for a desktop one pixel too narrow (too short with `--small`).
Use `activation` for combined input batches and a separate fresh Start.
Use `clear` for pending refusal, recovered text and clearing while muted.
Use `recovery` for the four illustrated endings and return to the demo.
Use `reconnect` for the interactive turn before submission and after
the draft appears. Unlike the illustration this runs the desktop reader.
Each creates a separate display and compares
synthetic pixel regions in memory. It does not inspect your desktop.
The separate display test uses a fixed fictional T1 projection with a
different answer from the spoken example. It checks every pixel in the
reply area, including a wrapped line, the umlaut and literal `& <OK>`.
Reconnect clears the draft before showing recovered text. Late events
cannot replace that answer. No reply audio is generated for this case;
the interactive window does not import callback traces.

The controller also injects the first Guided turn's old final text and
playback start, frame, end and stop during the second turn. It checks
listening, draft, playback grant and active playback in both languages
with every local/headphone pairing. The second fixture trace must contain
only that request, with one capture and one playback stream. This is a
local stale-message check, not a test of coordination between devices.

For an optional trusted offline V1 reader with matching test grants,
run from the project root. Do not send the stream to a terminal or log:

```sh
set -o pipefail
./build/virtual-test --v1 | /path/to/reader
./build/virtual-test --v1 stop | /path/to/reader stop
```

Only V1 JSON lines go through these test pipes. The clean German case
uses `example-01` and generations 1/2. The English interruption uses
`example-02` and 2/3: a queued frame, Stop, then one delayed frame.
The independent reader reports capture and played block counts only;
durations depend on the installed synthesizer. T1 stays separate:
the German case checks submit, delta, get and snapshot against the unchanged
[fixture](../tests/relay-draft1.json). A missing or mismatched fixture
stops that test before any stream bytes are written. A reconnect before settlement
uses one same-ID get. No new transport, authentication or product
permissions are implied.

For a separate trusted text projection, pipe the same decoded
`readers` suite shape as `tests/relay.cpp` to `./build/virtual-test --t1`.
Normally each case starts one independent text-only German controller
turn with request ID `example-01`. Exactly two cases ordered
`example-01`, `example-02` instead exercise the same controller with
the original German and English **Single** examples in sequence. This
history comparison is separate from the guided kite script and V1.
In an independent disposable offline Relay run the second submission
included the first question as context. Two ordered rows survived restart
and four reverse-order reads. The controller matched 20 observations
including delayed first-turn events during the second wait, duplicate
finals and competing success. Orphan, reversed and wrong-final cases
were refused. This checks projected history, not conversational inference.

Use `receive`, `observe` and optional `disconnect` steps;
the latter immediately requests recovery. Compare the expected preview,
final snapshot and recovery at each observation. A running snapshot
after a get keeps the view pending with an empty draft. A sequence gap
or a combined draft longer than 8192 UTF-8 bytes now clears the draft,
stops the local session and requests the same ID exactly once for that
detachment. Late deltas cannot cause another read. A recovered answer
is text only; once it settles, the owner can start a new turn.
Finish with
success, cancellation, interruption or failure. The separate display
test renders fixed examples of all four outcomes directly and after
recovery; non-success shows a status instead of an answer. The controller
checks the supplied snapshot, not the canned line;
it never synthesizes, displays or logs the supplied text. This test accepts
at most 1 MiB, 16 traces and 512 steps per trace, with one result line
on success. It is not a raw protocol parser. Use synthetic data only.
