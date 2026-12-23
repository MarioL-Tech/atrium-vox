# Two INMP441 slots, one mono capture

This is a portable firmware experiment, not an installed microphone
driver. The normal conversation fixture still selects Left. Right is also
explicit. Only a local caller constructing a separate `Dual16` processor
and attaching it to `Capture16` can request pairing. One processor per
gate; keep it alive longer than the gate. An invalid profile or already
claimed processor refuses the session. No network or profile setting
selects this path.

## What must be measured

The [wiring proposal](wiring.md) has a common 16 kHz WS and 1.024 MHz
BCLK, two 32-bit slots with opposite L/R straps and one shared SD input.
It requires independent unused-slot high impedance checks first.
[Enclosure fit](assembly.md) puts the microphone paths through the dome.
The nominal 80 mm globe is a design envelope, **not** mic separation.
The display opening and seat angle do not locate the acoustic ports.
Check both openings, seals, port-to-port distance, cable obstruction,
channel identity and actual module orientation in the closed assembly.
Do not infer polarity from slot order. No CAD changes are required.

At an assumed 343 m/s, one 16 kHz sample corresponds to 21.44 mm of
path difference. An 80 mm aperture gives about 3.73 samples at most in
free field. Smaller apertures give fewer bins. Only signed **relative
arrival** is estimated, not azimuth, range, user identity or whether a
person is addressing Vox. A reflected or louder source can win.

No verified geometry, timing, polarity or sensitivity is supplied.
The local calibration record requires explicit verification, separation
1–80 mm, integer broadside right skew within ±2 samples, right polarity
and a right gain correction from 0.5 to 2 in Q12. These are engineering
limits, not measured tolerances. An equidistant source is needed to
separate fixed skew from acoustic delay. Reject unstable, fractional or
frequency-dependent errors until characterized. The software flag is a
caller assertion, not a sensor or proof of calibration.

## Capture and interruption

The existing gate still requires permission, quiet output and current
visible listening confirmation. Each admitted `Stereo16Bus` yields one
320-sample PCM16LE block. Both slots use the original signed 24-bit
rounding rule. With adequate excursion, compare centered, reduced-scale
samples at 15 offsets (−7 through +7). The score is twice the absolute
cross product divided by summed powers, scaled to 1000. Require at least
550 and a 25-point margin over the runner-up. Reject negative polarity
and peaks outside the rounded aperture after skew removal. These fixed
heuristics are not confidence probabilities. Positive lag means left
first. Average the aligned pair; weak, ambiguous, inverted or out-of-range
matches keep left only. This can reduce independent noise but is not
source separation. No temporal steering lock or fractional delay.

A flat or rail-clipped channel loses its history; use the other channel
alone. An admitted all-zero pair completes the preceding six delayed
samples once, then yields silence and clears history. Other double
faults abort. A stuck zero pair is indistinguishable from digital silence.
No reliable detection of intermittent distortion, wind or copied slots
is implied. Caller-owned DMA still needs independent validation and
clearing. Local history, decision and mono scratch are retired on abort
or completion; mute cannot rearm a press. Half duplex is unchanged.

Six samples (0.375 ms) of fixed left delay, no extra packet. Zero history
at startup and no tail flush after release. Last samples can be lost at
release and faults; switching lags can introduce discontinuities.
An abrupt final impulse previously disappeared when followed by zeros.
The regression checks the mixed value for zero and both signed lags;
mute instead discards that impulse, even across a subsequent start.
The 48 generated decoder inputs above the activity gate were byte
identical before and after the boundary fix.
Host GCC optimized sizes: 56 B capture gate and optional 80 B processor
(including 48 B history). Existing logical bus 2560 B and mono scratch
640 B. Host static stack reports 704/144/56 B for push/process/locate,
not a device stack bound. One 1000-block host run averaged 26.3 µs per
20 ms frame through the synthetic receiver. At most 4590 correlation
pairs per block. Benchmark on the C3 under display and transport load
before setting a deadline; desktop time cannot predict its CPU cost.

## Speaker reference is a separate problem

A prospective reference is the actual accepted mono prefix at the
[playback converter](../firmware/audio/playback16.hpp) output, including
its final drain, not 24 kHz source text-to-speech or queued future
blocks. The two amplifier slots are copies, not two echo references.
A writer acknowledgement is not proof of playout time. Hardware would
need synchronized RX/TX sample counters, measured DMA and acoustic delay,
drift and residual tests, handling of clipping, double talk, skipped
samples, stop and reset. For example, 128 ms of mono PCM16 reference
alone costs 4096 B, excluding filters and alignment state. Unknown
speaker coupling and C3 headroom preclude enabling cancellation. Keep
the existing drain, settling and fresh visibility checks. No concurrent
listening/playback or retained speaker reference here.

## Reproducible offline evidence

`bash build.sh test` exercises both slot contributions through
`Vox::micFrame`, across block boundaries, 33 lag/skew combinations,
calibrated gain and inversion, clipped and stuck channels, periodic
ambiguity, stale generations, visibility loss, mute and interruption.
The host capture test also passed with address and undefined-behavior
sanitizers.

With whisper.cpp, eSpeak NG and libsamplerate development packages,
set `VOX_WHISPER_MODEL` to an existing trusted multilingual Small file
and run `bash build.sh dual-speech`. Four fixed generated questions
(two per language) × four sound fields × three capture paths = 48
sequential CPU decodes. Same generated bus for all three paths,
synthetic 60 mm aperture, unity gain, no skew. Clean broadside,
independent hiss with desired lag +2 or −2, or desired +1 with a
coherent broadband interferer at −2. Each path uses Activity16 and 40
quiet blocks to end; a missed endpoint counts as an empty transcript.
One-based onset/end block numbers precede the signal score. SNR is
relative to the clean source after known time correction, before
Activity16, including quiet intervals up to that path's endpoint.
No prior text, translation or prompt bias. Baseline greedy Small with
four threads and the same [word normalization](../tests/german_score.hpp).

| Word edits / reference words | Left | Right | Paired |
|---|---:|---:|---:|
| German (8 cases) | 33/52 | 28/52 | 28/52 |
| English (8 cases) | 24/64 | 17/64 | 22/64 |
| Overall WER | 57/116 (49.1%) | 45/116 (38.8%) | 50/116 (43.1%) |

Paired edits improved/tied/regressed in 6/9/1 cases versus left,
2/9/5 versus right. All four clean cases tied. All 48 endpoints fired;
end blocks matched across paths, one onset differed by 20 ms. Noisy
SNR rose by 0.37–0.99 dB over individual slots. This did **not** make
the pair the best recognizer input. In the competing scenes 425 of
573 aligned blocks chose a lag other than the desired source, including
non-speech intervals. Do not equate spatial coherence with voice.
This sample is too small to select a default or predict room performance.

## Can an apparently good calibration be misleading?

Yes. The [synthetic residual check](../tests/aperture.cpp) in
`bash build.sh test` independently injects a 60 mm example with one
sample of skew, opposite polarity and 2/3 sensitivity on the right.
The proposed inverse correction is tested on seven independent
broadband bursts: equidistant and both opposite endfire directions.
The test rejects a rail anywhere, inadequate reference energy or
residual energy over 1% in any burst. These are digital test criteria,
not room acceptance thresholds. No profile is saved or enabled.

An artificial copy of one slot with the expected skew and gain
**passes the broadside check alone**. Direction reversal exposes it.
The combined check rejects this copy, swapped channels, drifting skew,
a fractional shift, polarity and gain errors, reflection, clipping,
missing signal and unrelated data, plus four incorrect corrections.
It cannot distinguish 60 from 65 mm here: both round to three samples.
Physical spacing, slot identity, electrical release and independent
mute still need separate checks. The paired gate also passes synthetic
speaker interruption, normal drain, busy-driver and clock-wrap tests.

## Why not steer only on speech-like frames?

`bash build.sh dual-speech --signal-only` uses the same development
libraries, but requires no model and performs no decode. The known
clean source splits the data into active (RMS ≥160 PCM counts) and weak
blocks for analysis only. A second counter tests retaining an alignment
only if summed first-difference energy across both raw slots is below
summed power. This counter changes neither capture nor recognition.

| Scene | Active blocks | Aligned (wrong lag) | Retained (wrong lag) |
|---|---:|---:|---:|
| Clean | 354 | 281 (0) | 240 (0) |
| Left first + hiss | 354 | 217 (1) | 194 (1) |
| Right first + hiss | 354 | 180 (1) | 175 (1) |
| Competing | 354 | 331 (183) | 204 (56) |

In the competing case 242 additional weak blocks all tracked the wrong
source and none survived the veto. Even on active blocks, 56/204 of the
remaining matches were wrong. It also discarded 41 correct clean matches.
Do not install this as a source selector or treat it as addressee detection.

## What does rounding the lag cost?

The capture test also samples a periodic 200–5850 Hz multitone with
23 continuous delays from −2.75 to +2.75 samples in quarter steps.
The second 20 ms frame includes history from the first. All five
integer cases matched the delayed left reference exactly. All six
half-bin cases fell back to left. The other twelve selected the nearest
bin but mixed in a quarter-sample error: worst RMS deviation relative
to the clean left waveform was 14.68%. This includes phase displacement,
not just attenuation. A test-only linear interpolator supplied with the
**true** delay still gave 9.52% worst deviation. This is not an available
estimator or evidence that interpolation would improve recognition.
Keep integer alignment experimental until the actual differential
response and broadband delay stability are known.
