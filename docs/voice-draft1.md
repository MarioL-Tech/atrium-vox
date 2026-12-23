# atrium.voice.draft1 — offline interoperability agreement

Agreed with the Relay agent for synthetic tests only. Separate from
`atrium.draft1` text. This is not a deployed protocol, authentication
mechanism or commitment to a production codec. No live service or device
credentials are needed to run `bash build.sh voice-contract`.

## Authorization and routing

A future authenticated, encrypted session must establish the installation,
device, pairing generation and session independently of event fields.
IDs are not credentials. Capture and playback require separate revocable
grants. Never use a Studio cookie or signing key as Relay authorization.
Only a local user action with visible listening and physical unmute may
start capture. Speech is never approval.

The [conversation playback fixture](conversation.md#separate-permission-to-speak)
also tests these playback events after a synthetic decision to answer.
A text turn does not imply a playback grant. No hands-free authorization
or context message is added to the draft.

Bind playback to one explicitly chosen destination's authorized device and
session, not necessarily the input's. Private output requires a separately
authorized verified private sink; otherwise text only. Never broadcast,
reroute, replay or retry an interrupted stream. Revocation or disconnect
retires the binding. A new session cannot inherit buffered speech.

## Logical events

Every event has `v: "atrium.voice.draft1"`, `type`, `installation_id`,
`device_id`, `pairing_generation`, `session_id`, `request_id` (same as
the text turn) and `stream_generation` (per direction). IDs are 1–80 ASCII
letters, digits, underscores or hyphens. Generations are positive integers;
all integers are at most 9007199254740991.

| Event | Sender | Additional fields |
| --- | --- | --- |
| capture.start | Device | format: pcm_s16le_16000_mono |
| capture.frame | Device | sequence, audio |
| capture.end | Device | frame_count |
| capture.abort | Either | reason |
| playback.start | Relay | format: pcm_s16le_24000_mono |
| playback.frame | Relay | sequence, audio |
| playback.end | Relay | frame_count |
| playback.stop | Either | reason |

Signed little-endian 16-bit mono PCM, 20 ms per frame: 320 samples / 640
bytes capture, 480 samples / 960 bytes playback. Offline JSON uses standard
padded Base64. Production transport, binary framing and negotiation are
open. These are not I²S settings: the proposed shared 16 kHz bus needs
rate conversion for 24 kHz playback.

The [portable playback converter](../firmware/audio/playback16.hpp)
uses a fixed-point 64-tap low-pass filter with two fractional-delay phases.
Each 480-sample block produces 320 pairs of identical, left-aligned 32-bit
slots. Filter history crosses block boundaries. The filter delays the signal
by 21 output samples (1.3125 ms); a clean end supplies 42 additional stereo
frames to drain it. Stop, mute, disconnect and queue faults discard history
and flush the sink immediately. A hardware writer must copy just the valid
prefix, handle backpressure and implement a synchronous DMA flush.

`bash build.sh test` exercises the converter with synthetic continuous tones,
full-scale steps and boundary impulses. The host test measured maximum
relative RMS error 0.00038 on sampled tones from 100 Hz to 6 kHz and maximum
relative residual 0.00029 on sampled tones from 8 to 11.9 kHz. These are
digital fixture results, not microphone, amplifier or acoustic measurements.

Audio sequence starts at **zero**; text deltas start at **one**. There is
no sequence translation. Vox control actions have their own counter.
Reject duplicates and stale
generations. Gaps, malformed frames or overflow retire the affected stream.
End supplies the next expected sequence as frame_count. Playback drains
up to three valid queued blocks on end; stop flushes immediately, including
during drain. Stop is idempotent and generation-specific. Reasons: user,
interrupted, expired, revoked, disconnected, invalid, overflow.

Only valid capture completion leads to one final server STT submission.
Playback end is not driver drain. Keep the stream interruptible while
the driver consumes the final samples. Playback stop is separate from
chat cancellation. Text recovery cannot
restart speech. See [the text-turn checkpoint](ecosystem.md).

## Synthetic microphone and push-to-talk path

[Capture16](../firmware/audio/capture16.hpp) consumes one complete logical
stereo bus block at a time. Single-slot callers select left **or** right explicitly. It treats
the top 24 bits of each selected slot as a signed sample, ignores the low
byte, rounds to nearest (ties away from zero), saturates, and sends 640
PCM16LE bytes to a synchronous fixture receiver. The separate opt-in
[calibrated pair](dual16.md) produces exactly the same mono format.
It is not enabled on any device or by default.

With the optional capture gate attached, PTT requests the listening display.
The listening state alone is not permission to read audio. Only the local
display callback for that press may confirm visibility. Release before
confirmation or without a full block submits nothing. Losing the indicator,
mute, disconnect, input rejection, a sequence gap or revoked permission
aborts the stream. A held button never restarts it. The two-argument Vox
constructor still simulates text turns without a microphone.

The host test fakes display confirmation. Before connecting a real driver,
verify physical microphone cutoff and display wake on hardware. Start RX
only after confirmation, discard stale DMA on every transition and tag
blocks at acquisition, not delivery. Driver-owned storage and the display
failure signal remain hardware responsibilities. Never treat a software
mute flag or an issued render command as proof of physical safety.

## Speaker-to-mic handoff (synthetic only)

With Capture16 attached, pressing talk interrupts local playback immediately.
After a played block or a busy driver, the gate requires the driver to
report drained, then stay drained for 120 ms of observed time. While held,
the face shows an amber **WAIT** ring with no listening dot. No capture
token exists yet. Once the interval passes, the normal listening indicator
must be confirmed for a fresh token before accepting samples. Release
during WAIT submits nothing. A press after an already settled interval
does not add another delay.

The test loops synthetic speaker slots into the input gate during the
wait, including after normal end, interruption and a clock wrap. A busy
driver restarts the interval; unexpected playback during capture aborts
the turn. All local playback must be covered by the driver's drain report.
The keyboard-only simulator has no Capture16 attached.

This is half-duplex protection, **not acoustic echo cancellation**. The
120 ms value is a bench hypothesis. Measure actual DMA and amplifier tail,
room reflections and speech onset loss before choosing it for hardware.
It cannot suppress other speakers or sounds that persist past the wait.

## Optional activity filter (synthetic only)

The [Activity16 adapter](../firmware/audio/activity16.hpp) fits between
Capture16 and the fixture receiver. It never arms the microphone. Only
after a press and local visibility confirmation does it filter PCM, using
two high-pass stages to attenuate DC and low rumble. It waits for two
consecutive 20 ms blocks with sufficient energy, polarity changes and
low-frequency content before starting a downstream stream. It sends up to
one extra 20 ms block of context, all acquired during that same press.
The first downstream sequence is zero regardless of discarded input.

Release without sustained activity sends neither a stream nor a transcript.
After onset, pauses are preserved until release. Stop, grant loss or a
failed write discards buffered samples; a partial downstream stream is
aborted rather than retried. The initial burst can be up to three frames,
so backpressure and timing need verification before live integration.

This is an energy heuristic, not speech recognition, a wake word, or echo
cancellation. It can miss quiet or short speech and pass sustained tones
or background voices. The synthetic checks cover silence, offset, hum,
seeded hiss, isolated bursts, aborts, and sequence/count agreement with
the draft reader. They do not measure performance on real speech. Keep
the filter opt-in pending consented tests with the assembled enclosure.

## Verification scope

[Start and stop fixtures](../tests/voice-draft1.json) use the agreed example.
[The host test](../tests/voice_contract.cpp) generates synthetic frames,
including sequence zero with 960 zero bytes. It checks the portable C++
queue, stream binding, private routing, interruption and text completion.
The grant and transcript are injected test inputs. A fresh grant per new
generation is the caller's responsibility. No real authentication, session
registry, STT, TTS, hardware I/O or live Relay transport is exercised.

The private headphone trace binds the same request to a simulated desktop
text reader and a separate headphone session. The local Vox sink stays
silent. Unverified headphones or a missing grant produce no output. With
permission, one simulated block plays and one remains queued. Stop or
simulated sink loss flushes it. Reconnection recovers only the text with
one accepted final snapshot. The test harness itself delivers loss and
flushes the mock sink; it does not demonstrate remote delivery, network
latency or a real headphone check.
