# Talking to Actuarius without a wake word

The first sentence can be “Wie wird das Wetter heute?” and the next
“Und morgen?”. Neither needs a name, wake phrase, button or special command.
This is a product requirement and an **offline simulation**, not permission
to turn on a real microphone.

Run `bash build.sh conversation` with C++17, pkg-config, eSpeak NG with
seed support and libsamplerate. It synthesizes those two examples and
their English equivalents in RAM, then checks the turn boundaries and
default Actuarius binding. No microphone, sound output, transcript, file
recording, model or service. It does **not** recognize words or answer
the questions. `bash build.sh test` runs the core cases with synthetic
tones and silence without the speech dependencies.

The separate [CPU speech pipeline](pipeline.md) runs actual transcription
and reply synthesis on synthetic input. Its small weather dialogue tests
context-sensitive responses, not general conversation understanding.

## When should Actuarius answer?

An utterance is only a candidate, not an instruction to respond. Relay
should decide whether it was addressed to Actuarius and whether a reply
would help, using the current conversation before creating a chat turn or
synthesizing speech. A question mark or recent reply alone is not enough.

| Context | Expected action |
| --- | --- |
| Someone talking to a visitor, TV dialogue, thinking aloud, unclear addressee | Discard; no chat, action, or spoken clarification |
| Acknowledgment that closes an exchange, e.g. “Okay, thanks” | No answer needed |
| Clear question to Actuarius, including “And tomorrow?” following a weather answer | Answer if appropriate and permitted |
| Written response requested | Chat only; block playback |

The fixture **injects** these decisions; it cannot infer context. A missing
decision closes listening after five seconds without rearming. Only a
valid explicit ignore allows another listening epoch without a reply.
Each decision applies to
one candidate only. Even a spoken-answer decision cannot override a
silent binding, private-output restriction or another destination. Live
use would additionally require a fresh authorized playback grant. Ignoring
an utterance here prevents chat submission, not the preceding audio
processing needed to assess it.

## Separate permission to speak

Run `bash build.sh voice-contract` to exercise the [offline playback
bridge](../sim/conversation_playback.hpp) with the existing text and voice
fixtures. Relay's agent confirmed the intended cases: silence for ambiguity,
acknowledgments and other conversations; an answer for a direct question
or a relevant follow-up; verified headphones or text for private replies.
The tests here exercise the Vox side only, not a live Relay process.

1. A spoken-answer decision allows a synthetic chat submission. By itself
   it does **not** open the speaker. Text-only and ignored candidates cannot
   be upgraded by arriving audio.
2. The trusted harness separately binds a one-reply playback grant to the
   local candidate ticket, installation, device, pairing generation, session
   and request. The public Vox speaker rejects private replies and grants
   intended for private sinks. Stream generations are direction-specific.
3. Only a matching `playback.start` opens that stream. Early audio, a stale
   ticket, or a previous turn's grant cannot start the next reply. A stop,
   fault or revocation flushes queued sound without canceling the text chat.
   A clean end allows the queue to drain before another listening epoch.

There is no new wire event for silence. Context decisions and grants are
trusted test inputs, not results from an implemented addressee classifier.
The tests do not establish that a real TV or bystander will be detected.

## Session behavior

- [Conversation](../sim/conversation.hpp) starts off. A trusted owner
  enables one session, not one sentence. It cannot unmute the device.
  There is no activation path from a model, spoken command or ordinary
  agent action. The fixture uses 15 minutes as a provisional maximum,
  not a chosen product setting. Silence between questions does not
  require a wake word.
- A fresh visible listening indication is required before each input
  epoch. While waiting, the device must process room sound locally.
  [Activity16](../firmware/audio/activity16.hpp) holds up to three 20 ms
  blocks in RAM. Two consecutive active blocks start a synthetic stream,
  with at most one preceding context block from that visible epoch.
  Quiet waiting does not start a stream.
- A pause of 800 ms ends the candidate. Longer sentences with pauses can be
  split incorrectly. Continuous activity reaching 30 seconds aborts
  instead of submitting a partial turn. Both limits are experimental.
- No microphone input during processing or reply playback. Clean matching
  completion at Vox permits another turn after driver drain, the existing
  120 ms speaker guard when applicable, and fresh indicator confirmation.
  Nonlocal replies end this demo session; safe rearming needs a trusted
  completion signal for the chosen output. This also applies if chat
  stays here but a spoken reply is routed to headphones, laptop or TV,
  or suppressed by output policy. Local text settlement neither starts
  listening nor tells the remote speaker to stop. Explicit text-only
  decisions are distinct; they bind no speaker and need no playback grant.
  The desktop route fixture retires interrupted replies synchronously:
  a delayed grant or completion before the next tick cannot restore them.
  A one-turn choice does not clear a persistent speaker hold. Fixed local
  greetings are outside the hands-free grant and remain disabled throughout
  that session. No simultaneous barge-in.
- Stop, mute, disconnect, lost grant, lost listening indicator, input gap
  or expiry aborts capture. No automatic restart after reconnect or unmute.
  Stopping local playback does not cancel the underlying chat.

## Stalled display test

The host test can require periodic scanout confirmation during capture.
In this fault injection, a 100 ms gap closes listening even without an
explicit display failure. The check runs before accepting a frame,
refreshing the indicator or processing a tick. Late confirmation cannot
rescue an expired epoch. Recovery needs owner opt-in and a fresh indicator.
The value is illustrative only; other fixtures model explicit failure
signals instead. A physical implementation still needs trustworthy
scanout feedback and an independent cutoff if the whole loop hangs.

## HF1 endpoint comparison

`bash build.sh voice-contract` also runs [HF1 A–F+](../tests/hf1.cpp)
and checks the absolute cap across repeated admissions.
This uses one synthetic millisecond clock and a mock Relay submitter.
It does not compare clocks across machines or establish production leases.
Candidate validity starts at the device endpoint (1000), not receipt
(1400). A matching decision at 5999 consumes once; at 6000 it is too
late. Earlier grants, revocation, stale session or pairing, unknown
freshness, invalid decisions and disconnects fail closed. No retry.

The joint fixture uses a 30 s idle limit and 300 s absolute cap, not
the standalone 15-minute demonstration or a product setting. Vox measures
idle from enable or admission, not from ignore, transport or playback end.
An admitted reply can play after the candidate deadline only under its
own valid grant. After playback end, stop can still flush queued audio
and the driver tail. A clean drain at 7100 allows a fresh indicator
at 7220. In F+, admission at 5999 gives an idle cutoff of 35999 even
when the answer is still pending. Both cases leave the text turn intact.
Unconfirmed remote completion never reopens the microphone. In HF1 only
the bound playback bridge can complete a spoken reply after playback.end;
text settlement by itself cannot rearm before start or in an empty queue
between frames. Text-only turns retain their own completion path.

The same test includes an independent-clock stress case, **not** a
protocol. With a trusted upper bound on age at receipt, add elapsed time
on the receiver's own monotonic clock and an upper bound on its error.
At 5000 ms or more, unknown bounds or clock regression, deny. The
device-side deadline still applies independently. With 400 ms initial
age, zero clock error and 100 ms queueing, [H1](pipeline.md) German and
English p95 STT leave strictly less than 2143 and 2174 ms respectively
for everything else. These are illustrative budgets, not measured Relay
latencies. No live source of trustworthy clock bounds has been established.

## Local interruption check (test only)

The same host test uses [PlaybackRetirement](../tests/playback_retirement.hpp)
to ask why a source is still blocked after Stop. The text reply is already
settled. One block reached the synthetic driver and another is queued when
the playback bridge accepts End. Stop flushes that queue without finishing
playback, reopening capture or cancelling the private conversation. Only a
matched **pre-Stop** End counts. Even an exact late End cannot repair a miss.

The fixture supplies the original sink lifetime and separate driver reports:
clearing the local busy bit is not evidence of drain. In this example the
120 ms guard starts at drain (7070), overlapping disposal of a late worker
result (7091). A ready but uncollected result still blocks. At 7189 the guard
is incomplete. At 7190 the test also checks the source is idle. A changed
binding, unknown drain or interruption during the guard blocks this attempt.

One sample per millisecond and one controlled future are test assumptions,
not a device polling rule or evidence of acoustic silence. **Locally quiet**
describes one observation only. It grants no transfer or next turn, says
nothing about another endpoint and is not part of HF1 or Hx1.

## Before live use

Activity is **not** proof someone is addressing Vox. A TV, a visitor or
even a tone can trigger it. This mode could send nearby speech to STT;
it must not be presented as private speaker recognition. Require explicit
owner consent, an immediate independent microphone cutoff, clearly visible
monitoring and transmission states, revocable device/session authorization
and no recording retention. Never use speech as approval. A dark panel
must not silently monitor the room.

The [voice draft](voice-draft1.md) does not grant hands-free permission.
Real owner controls, session duration, end-of-speech tuning, handling
background speech, and hardware testing are still open. No always-on
default, network protocol or persistent grant was added.
