# Buttonless wake feasibility: reject the template baseline

Run `bash build.sh wake-probe` with C++17, pkg-config, eSpeak NG with
`espeak_ng_SetRandSeed` (tested with 1.52.0.1) and libsamplerate.
[The fixture](../tests/wake_probe.cpp) synthesizes only fixed phrases in
memory. No microphone, sound output, audio files, network or wake events.
It is separate from the activity filter, capture controller and firmware.

## Experiment

For each candidate, compare two templates (German and English) against
six (also the f2 and m2 variants in each language). Use the same seeded
synthesis sequence in both runs. Build templates at 155 words/minute.
Calibrate the cutoff to accept the two base voices at 175 words/minute.
Test base, f3 and m3 variants at 135 and 195 words/minute, in both languages.
Each candidate has 12 target clips, 48 confusable clips (including the name
alone), and 36 ordinary phrases. Also check ten seconds each of silence and
seeded hiss. Synthetic variants are **not** independent human speakers.

[The scorer](../sim/wake_probe.hpp) extracts 16 centered log-power bins per
20 ms mono block at 16 kHz. A rolling dynamic time warping row per template
scores possible alignments without retaining incoming audio. The lowest
score over the entire clip and all templates wins. This gives the matcher
multiple opportunities to detect a phrase, not just one fixed endpoint.

| Phrase | Templates | Calibrated hits | Calibrated false hits | Most hits before any false hit | False hits to catch all targets |
| --- | ---: | ---: | ---: | ---: | ---: |
| Hey Vox | 2 | 1/12 | 0/84 | 3/12 | 45/84 |
| Hey Vox | 6 | 1/12 | 0/84 | 3/12 | 39/84 |
| Hey Actuarius | 2 | 2/12 | 0/84 | 7/12 | 56/84 |
| Hey Actuarius | 6 | 2/12 | 0/84 | 7/12 | 36/84 |

The last two columns use the test scores after the fact to show the tradeoff,
not to recommend a production threshold. Both candidates missed **all**
German targets at calibration. Neither silence nor hiss triggered. These
numbers are fixture-specific, not predictions of false wakes per hour.

## Budget and decision

For one phrase, host fixed arrays use 3,208 or 9,624 bytes for templates
and 808 or 2,424 bytes for rolling costs. One input block is 640 bytes and
one feature vector is 16 bytes. This excludes stack, synthesis, resampling,
audio drivers, networking and all other Vox state. The extractor runs
256,000 resonator iterations/s with wide arithmetic before matching. No
ESP32-C3 timing or combined heap result is implied.

Do not wire this scorer into capture. More templates tripled the matching
storage without improving the number of targets separable from negatives.
A next comparison would need a small trained streaming keyword model with
documented C3 support, phrase coverage and redistribution rights. Check
runtime scratch, flash fit in **both** OTA slots and worst-case frame time
under Wi-Fi/display load. Real room, TV, self-playback and speaker tests
require separate permission. No wake phrase has been selected.

A local detector would still process ambient sound. Require explicit opt-in,
independent hardware mute, visible monitoring and a distinct visible capture
indication before any transmission. Discard pre-trigger samples. A match
must never authorize pairing, approvals or administrative changes.
