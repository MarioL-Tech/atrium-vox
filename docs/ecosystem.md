# Atrium voice integration

Architecture decision, not a deployed service or a wire protocol. Use Relay
as the conversation authority for Vox, phone and desktop. Share server-side
speech recognition (STT) and speech synthesis (TTS) across clients. Keep the
physical safety controls on the device. Do not fork chat history per speaker.

| Component | Responsibility |
| --- | --- |
| Vox | Physical mute, owner-enabled conversation mode, visible listening, bounded audio buffers, local stop, expressions and offline routines |
| Relay | Authenticated devices, chat and turn identity, bot selection, grants, revocation and explicit output routing |
| Shared voice service | Transient audio to final text; approved reply text to interruptible audio. German (informal) and English. No tool or approval authority |
| Phone and desktop | Chat, owner controls and optionally authorized microphone or playback endpoints |
| TV | Optional explicitly selected output, never a default listener or approval surface |
| Vox Studio | Local device configuration, pairing and signed updates. Studio access is not a Relay login |

## One turn across devices

1. Bind an authorized input device to a Relay conversation. Actuarius is
   the default; selecting a specialist affects one turn only. Start capture
   only with physical unmute and a confirmed visible listening indicator.
   The [conversation prototype](conversation.md) models one owner opt-in
   for multiple turns without a name or wake phrase. This requires separate
   session authorization before live use; the current wire draft is unchanged.
2. Stream to the authorized speech service. Relay must first determine
   whether Actuarius is being addressed and a response is warranted.
   Discard uncertain or unrelated speech; otherwise submit only the final
   transcript once. Speech output requires a separate decision for each
   reply, not just an active conversation. No raw recording retention, audio
   replay or transcript logging. Normal chat history policy still applies.
   Local STT does not mean that a configured external model runs locally.
   A low-cost model for post-transcription assessment is a Relay-side
   candidate, not an ESP32 dependency or permission to send ambient speech
   to a provider. The device's capture and playback vetoes remain independent.
3. Keep the reply in that chat. A request to play through headphones changes
   the audio destination, not the conversation. Do not infer the destination
   from headset presence, computer activity or model-generated text.
   Vox is the default before any remote is selected. If an explicitly
   preferred remote is unavailable, keep later replies text-only until
   the owner explicitly selects an available speaker. Reconnection cannot
   restore audio. A one-turn choice applies only to its own submission;
   it never clears a hold on the persistent preference. Private speech
   always requires a verified headphone sink; otherwise use text.
4. Only approved reply content reaches TTS. Bind playback to one authorized
   destination, session and turn. Stop locally first, discard buffered and
   late audio, and invalidate remote playback without cancelling the chat.
   On endpoint loss do not move the remaining speech to another speaker.
   Reconnection starts clean. No speech or speaker match can grant approval.
5. Without Relay, indicate unavailability locally and keep local controls
   responsive. Never queue microphone input for later transmission.

## Continue on Node or Vox

**Hx1 is an offline exercise.** Run `bash build.sh handoff` with C++17
from the Vox checkout, then `./build/vox-handoff --check` to repeat the
local status walkthrough. No window, account, model, audio device, shared
runtime or service. The [peer](../tests/handoff.cpp) prints fictional
DE/EN examples and checks the [local gates](../tests/handoff.hpp).
It does not move an existing private Virtual Vox session.

| Supplied directed statement in one connected conversation | Requested next handler |
| --- | --- |
| I’m working at my PC now. / Ich arbeite jetzt am PC. | Node |
| I’m back by Vox. / Ich bin wieder bei Vox. | Vox |

These are supplied transcripts with directed intent, **not** recognition,
location tracking or spoken permission. Repeating the current selection,
unclear or undirected speech, quotes, future plans, unrelated mentions
and multiple destinations should not switch handlers. The local walkthrough
injects decisions, including the other endpoint's confirmation. Only the
separate Relay-led exercise can test routing, real offline thread IDs,
the Node peer and one handler for the next fresh turn.

- **Before stopping:** check the exact destination, online, visible and
  already approved. If unavailable, say “Still on Vox” only with fresh
  confirmation that Vox is still active and authorized. No queued switch.
- **Once stopping begins:** fence submissions and revoke local input and
  output immediately. Discard buffered input and queued output. Keep any
  admitted turn in Relay under its original ID, without forwarding,
  cancelling, speaking or resubmitting it. The local ticket is not that ID.
- **After confirmed cleanup:** recheck the same target before selection.
  Selection is text only. Simulated mic input additionally needs local
  opt-in, unmute, a free listener and a fresh rendered listening indicator.
  Playback requires its own grant. Neither a lock nor a speaker preference
  selects a handler. No L1 lock is opened or transferred here.
- **Uncertain after the break:** pause new work on both sides, request
  local Stop where possible and choose again privately. Missing confirmation
  is not evidence of shutdown. Never restore the old handler automatically.

### Virtual Vox status walkthrough

**Owner-only manual preview**, from the Vox checkout in a graphical
session with a C++17 compiler, pkg-config, SDL2, SDL2_ttf, fontconfig
and DejaVu Sans. Build first; the second command opens the window.

```sh
bash tests/handoff-ui.sh --build-only
./build/virtual-handoff --owner-preview "$(fc-match -f '%{file}' 'DejaVu Sans')"
```

Press **Enter** or click **Next** to step through the supplied events.
**Tab** changes language without advancing. **X** stops the walkthrough;
**Esc** closes it. Stop is terminal, even during a switch.

1. Node is unavailable. The confirmed source stays on Vox.
2. A new request stops Vox. Only the simulated confirmation shows Node
   as connected. On the way back, Vox readiness is not yet selection.
3. Another switch lacks confirmation. The conversation pauses; even
   a late confirmation cannot resume it. No device is selected for you.

The [window](../tests/handoff_display.cpp) drives the same local Hx1
endpoint. It never starts the headless peer, Node, Relay or a speech
engine. **Microphone OFF** and **Text only** stay visible and independent
of selection. This is not an interactive device picker or a joint test.

**Automated check only:** `bash tests/handoff-ui.sh --check` uses private
Linux namespaces and disposable X sockets and locks. It requires Python
3.12+, util-linux, Xvfb, xdotool and ImageMagick 7. It compares DE/EN
window pixels and controls at 960×576 and 800×480. If isolation is not
available, skip the check; never substitute a host display.

### Headless peer boundary

For the joint exercise only, Relay starts a fresh process per leg as
`build/vox-handoff source|target FAULT`. The process binds the fictional
owner, conversation, Vox identity and generation for this one attempt.
One ASCII command and one flushed response per LF on private pipes;
no utterances, audio or chat IDs pass through them. EOF ends the fixture.

| Command | Successful response | Meaning |
| --- | --- | --- |
| `probe` | `ready` | Advisory only; target still idle |
| `retire` | `quiet` | Source fenced and cleanup confirmed |
| `take` | `taken` | Exact target rechecked; runner supplies prior break confirmation |
| `state` | `active` or `idle` | Local handler eligibility, not voice permission |
| `stop` | `idle` | Terminal local veto; no reactivation |

`blocked` never authorizes a transition. With `ok`, the source fixture
starts with a prior synthetic output block playing, another queued and
a late worker result pending. Capture abort is also tested separately
during partial input, not simultaneously with playback. The driver
confirms drain at local 20 ms, followed by the existing synthetic 120 ms
guard. At the 140 ms check, `drain` lacks confirmation, `guard` received
it one millisecond late, and `worker` lacks worker cleanup. Each blocks
acknowledgment despite local silence. Worker completion is a controlled
future, not an engine test. The target faults are `unavailable` at probe
and `lost`, `replaced` or `revoked` at take. No native clock comparison,
actual acoustic drain, physical scanout or production trust is established.

## Integration gates

- Reconcile with Relay's current text contract before implementing an adapter.
  Agree on separate input and output grants, turn deduplication, negotiated
  audio formats, cancellation and reconnection behavior. Never reuse Studio
  cookies, device signing keys or simulator tickets for Relay authentication.
- Test one synthetic turn from Vox to a chat visible on desktop, with audio
  routed to headphones. Verify the same reply appears exactly once, stopping
  audio leaves the chat intact, and no audio returns after reconnect.
- Benchmark CPU-only German and English STT and TTS with synthetic fixtures
  before selecting engines. Measure end-of-speech to final text, time to
  first audible reply, stop latency, memory and concurrent client load.
  whisper.cpp and Piper are candidates, not required dependencies.
- Verify physical mute, display, audio and interruption independently using
  [hardware bring-up](bring-up.md). PTT is a synthetic test control, not a
  button on Vox. The [offline wake experiment](wake-probe.md) rejected
  template matching; no local listening or wake trigger is enabled.

## Offline compatibility checkpoint

[Run the fixture](setup.md#optional-relay-compatibility-test) to exercise
the proposed `atrium.draft1` text boundary with the portable Vox playback
queue. The desktop adapter models one trusted synthetic submitter. It issues
one `turn.submit`, treats ordered `turn.delta` text as provisional, ignores
duplicates and discards the preview on a gap or disconnect. Recovery uses
`turn.get` with the original request ID, not another submission. A successful
`turn.snapshot` replaces the preview without producing audio. The first
accepted terminal snapshot wins, including cancelled, failed or interrupted.
Running is nonterminal. In recovery the simulator requests a snapshot
before accepting it; it does not consume detached events before that read.
Revoking the reader clears its preview, final, pending request and playback
ticket and permanently disables that instance. This is local suppression,
not deletion of Relay history or guaranteed memory erasure. The owner
must separately stop capture and flush any queued playback on grant loss.

The test interrupts queued synthetic playback, rejects late frames and
settles the chat separately. PCM, local tickets and stop notifications are
not wire messages. The separate [offline voice draft](voice-draft1.md)
exercises synthetic audio and permissions. No live authorization or delivery.

After `bash build.sh relay`, optionally run
`./build/relay-test /path/to/text-t1.json` with trusted synthetic test data.
The comparison uses only decoded `readers` steps. All 11 traces and 15
observations matched in the local T1 comparison. This does not validate
the raw frame suites: sender, byte bounds, BOM and duplicate-key handling
must be checked before passing decoded objects to a reader. A separate
[desktop-only raw fixture](roadmap.md) now checks those structural cases
against supplied test metadata. It is not a transport or an authenticator.
