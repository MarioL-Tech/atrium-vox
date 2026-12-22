# CPU speech pipeline: synthetic conversations

This optional desktop test connects the [conversation gate](conversation.md)
to real whisper.cpp inference and eSpeak NG synthesis. Both speech engines
run on the host. **Not ESP firmware, a running Relay instance, or an AI
answer service.** No microphone, speaker, network, account or model download.
It generates only fixed test audio in memory. The console reports case
names, timings and counts, not transcripts.

## Run

Use C++17, pkg-config, whisper.cpp (tested with 1.8.4), eSpeak NG with
seed support, libsamplerate, nlohmann/json and Mbed TLS 3.6. Use trusted
local libraries and a multilingual model, not an English-only model.

```sh
export VOX_WHISPER_MODEL=/absolute/path/to/ggml-small.bin
bash build.sh pipeline
# Include the original difficult German weather example:
bash build.sh pipeline --extended
# German recognition only: paired comparison on identical synthetic PCM
bash build.sh pipeline --german
# Fresh voices and held-out negatives (reports misses as failures)
bash build.sh pipeline --holdout
# Four simultaneous endpoints, one model, deliberate deadline pressure
bash build.sh pipeline --burst
# Local interruption with a full synthetic playback queue
bash build.sh pipeline --timing
```

The standard run checks 12 cases. Extended checks 15 and deliberately
reports missed answers as failures. Exit 0 means all expected decisions,
1 means an unexpected answer, 2 means missed answers or bad invocation,
and 3 means the five-second admission deadline expired. Timeouts close
listening and never count as successful silence. Only the test harness
opts in again for the next trial. Run one benchmark at a time.
Keep any locally supplied weights outside version control.

## What runs

1. eSpeak NG produces a fixed German or English line. Resample to 16 kHz
   and feed the left logical mic slot in 20 ms blocks after simulated
   unmute, owner enable and indicator confirmation.
2. Run Activity16 and the automatic endpoint, serialize the selected PCM16LE
   blocks through the offline voice draft and validate them at the receiver.
   The host buffers only the candidate for recognition (max 30 s). No
   pre-session input, file replay, retained audio files or live recording.
3. Run CPU whisper.cpp on the received audio. Language is set per scenario;
   there is no language detection or previous decoder context. A fixed
   German language hint is used for longer inputs, never the expected
   transcript. Pass only recognized text and the recent topic to the test rule.
4. An exact whole-phrase weather or temperature question can start a turn.
   “Und morgen?” or “And tomorrow?” is only relevant for 20 seconds after a
   completed weather reply. Unmatched speech clears the topic. No response
   label is passed to the recognizer or the rule. Expected answers are used
   only for scoring. Timeout, uncertainty and conversation closings do not
   submit a chat or generate sound.
5. For accepted turns exercise the text draft submit and a synthetic
   successful snapshot. The reply is canned, not a forecast. A separate
   per-reply playback grant and validated start precede synthesis. Generate
   24 kHz speech, validate the framed PCM, convert to 16 kHz stereo, check
   nonzero output, drain the filter and wait for a fresh listening epoch.

The same short follow-up is tested before, during and after a conversation.
A question addressed to another person must not prompt a reply. This
**cannot distinguish two people saying identical words** or tell whether
speech came from a TV. A recognizer that drops a name could cause a false
response. The phrase rule is a small test substitute for Relay, not a
production addressee classifier, permission system or authorization to
send room audio to a provider.

## German recognition check

The host experiment in [whisper_cpu.hpp](../tests/whisper_cpu.hpp) uses a
fixed German conversational prompt and a small vocabulary preference
(+0.4 logit for selected word starts after the first token). Terms are
tokenized with the loaded model. This biases recognition toward everyday
assistant topics such as public transport and weather. It does not force
a transcript, replace misheard words, or change the response rule.
All English clips and German clips shorter than two seconds (including
endpoint silence) use the original decoder. Prompting short fragments
caused a regression on “Und morgen?” and was rejected.

On the desktop with multilingual Small and four CPU threads, the revised
extended dialogue passed **15/15**: the previously missed German weather
question and follow-up both worked, with all nine negative cases quiet.
No request timed out. This is a tuned synthetic regression test, not a
general recognition rate. The prompt mentions weather and the vocabulary
includes prefixes that may also occur in unrelated words.

`--german` is a separate transcription comparison, not a conversation.
It decodes each post-gate buffer twice, with and without the German hints.
The [scorer](../tests/german_score.hpp) counts word insertions, deletions
and substitutions, ignoring case and basic punctuation, and reports whole
utterances matched exactly. The decoder never receives the reference text.
Negative cases are checked with the existing recent-topic reply rule.
The extra voices are eSpeak variants, not independent human speakers.

| Synthetic German clips (Whisper Small) | Original word edits | Tuned word edits | Exact utterances, before → after |
| --- | ---: | ---: | ---: |
| 16 development phrases | 14/78 | 7/78 | 11 → 10 |
| 12 more phrases, two voice variants | 23/67 | 21/67 | 4 → 4 |
| Combined | 37/145 (25.5%) | 28/145 (19.3%) | 15 → 14 |

Fewer word errors did **not** mean more perfect sentences. All cases outside
the dialogue grammar remained ineligible for a reply in this comparison.
Keep this tuning experimental until tested on a broader independent set.

## H1: fresh deliveries and held-out negatives

`bash build.sh pipeline --holdout` runs [36 fixed samples](../tests/holdout.hpp)
through capture, STT and the unchanged transcript rule, without sending
chat or audio. New voices and rates use the existing positive grammar.
Negatives include names before and after a question, quotations, refusals,
broadcast wording, near matches and a follow-up without a topic. Count
unintended matches even when slow; empty decodes and timeouts are separate.

First Small run: German 3/4 positives (missed the second direct question),
24/84 word errors, median/p95 2264/2357 ms. English 4/4, 17/83 word
errors, 2170/2326 ms. No unintended match on 14 negatives per language,
no empty decodes or timeouts. Exit 2 for the miss. These are isolated
decisions, not a continuous dialogue. A TV saying the exact same question
is **not** a distinguishable negative. HF1 A/D exercise identical synthetic
capture with different supplied context, not speaker recognition.

## Output timing

The dialogue reports host elapsed time from the synthetic endpoint to
the first converted block containing a nonzero sample. The sample offset
is a separate 16 kHz stream position. The host generates a complete
canned reply first and steps playback without sleeping; this is neither
first audible sound nor time from the last spoken word. No network or
agent generation is included.

`--timing` asks one question per language and interrupts a nonzero
reply with three more frames queued. The measured interval covers only
the synchronous local stop call, not detection, OS scheduling, speaker
drain or room echo. The test checks the samples were cleared, no tail
was played, a late frame was ignored and the settled text survived.

## Single-worker deadline stress

`--burst` generates four separate synthetic candidates and models their
endpoints as simultaneous. Queueing counts against each five-second
decision window. A steady-clock deadline is checked before calling
Whisper, via its abort callback during processing, and after return.
The device gate independently rejects late decisions. No transcripts
are submitted, even for on-time matches. Expected overload expiries
are reported separately and do not fail this stress test; on-time
recognition misses or a failed recovery decode return 2. This does
not implement a server queue or measure concurrent GPU or network load.

The abort callback is cooperative, not a hard execution deadline. In
one loaded Small run the first decode returned at 4731 ms; the second
returned at 8004 ms despite a 5000 ms deadline. Its result was discarded
and the last two requests skipped inference. A local privacy cutoff,
device tick or final admission check must never wait for the STT worker.
No guarantee of instantaneous worker termination or memory erasure follows
from rejecting an expired candidate.

On a second run even the first request missed the deadline (6453 ms).
A separate 100 ms window saw only one callback and returned after 4865 ms.
A newly generated English request was recognized after the aborted
German one. Do not interpret a successful stress-test exit as throughput:
zero timely results is a possible outcome.

## Initial isolated CPU measurements (before the German tuning)

Four recognition threads, one request at a time, desktop host. With the
multilingual Small model, the extended run answered the German temperature
question, English weather question and both relevant follow-ups. All nine
negative cases were quiet. The original “Wie wird das Wetter heute?” was
misrecognized, so its follow-up also stayed silent: **13/15**, not a
general accuracy estimate. Direct synthesis without the capture filter
also failed on that question. The basic set uses a clearer temperature
question selected after testing; these are regression examples, not a
held-out evaluation.

The extended run took 2.08–2.24 s per transcription and 2–3 ms to generate
each short reply. This excludes the 800 ms end-of-speech pause, model
loading, any real chat generation, network delays and physical playback.
Audio is stepped in a simulated clock. Shortening the encoder context to
300 or 500 positions made inference faster but lost the German follow-up,
so neither change was kept. Base took 0.58–0.66 s per transcription in
another extended run but missed five of the six intended replies. Both
runs use the same scripted inputs, not necessarily bit-identical audio:
successful replies also advance the speech synthesizer state. No speech
engine is selected for deployment.

Next: validate independent voices, ambiguous and interrupted exchanges,
actual Relay decisions, privacy and resource use under concurrent CPU load.
Real speech, server access and hardware capture require separate approval.
