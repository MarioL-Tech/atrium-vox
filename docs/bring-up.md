# Hardware bring-up

The [bare-board USB probe](native.md) passed on the ESP32-C3 SuperMini.
The following peripheral checks remain outstanding.

Vox has no user button. PTT and press/release below describe synthetic
test events, not a physical control or permission to start listening.
Keep real capture disabled pending an approved buttonless trigger, visible
listening indication and independently verified microphone cutoff.

Run `bash build.sh test` and `bash build.sh voice-contract` first for the
[synthetic capture and playback checks](voice-draft1.md). These do not
verify mic slot alignment, visible panel output, DMA or the mute switch.

Stop at any failed check. Record the board revision, instruments, settings,
numerical results and pass criteria for each stage. Use synthetic test signals
and transient measurements, not speech. Ask before flashing, recording speech,
contacting services or modifying other repositories. No hands-free claim.

1. **Unpowered review**
   - [ ] Print the [A4 paper inserts](../hardware/printable/display-fit.svg)
     at actual size. Verify both rulers, then compare the ring at the
     intended display plane from your seated position. The exported
     `Equatorial dome.step` has a Ø33.4 mm opening (1.6 mm straight bore)
     and Ø36.2 mm pocket. The display model has Ø32.4 and Ø35.6 mm
     reference circles, leaving nominal centered radial margins of 0.5
     and 0.3 mm respectively. These are not measurements of the print.
     Check real clearances, alignment, cable bend and solder height before
     tightening the retainer. Never use the screws to force the glass in.
   - [ ] Compare the paper result with `python3 sim/bezel.py`. Open
     `build/print-check/ring-comparison.svg` locally. Substitute measurements
     with e.g. `--opening 33.4 --depth 2.0 --offset 0.3 --angles 0 20 40`
     (mm, degrees). Depth is from the pixel plane to the outer lip; the
     default 1.6 mm is the bore alone, not a measured screen depth.
     Use the angle between your sightline and the screen normal, not
     the housing tilt. The parallel-ray estimate uses a circular lip
     and a worst-direction centering offset. It ignores glass refraction,
     print irregularities and pixel rounding. A negative margin means
     some of the outer edge is hidden, not necessarily a broken ring.
     Run `python3 tests/bezel.py` to check against sampled viewing rays.
   - [ ] Resolve [BOM](../hardware/BOM.md) and [pin table](wiring.md) against
     markings, schematics, datasheets and continuity. Check clearance, cable
     strain, mic port seals and speaker isolation in the finished enclosure.
   - [ ] Validate worst-case supply, regulator and thermal margin. Confirm
     amplifier/load rating, reset mute and speaker terminals. No GPIO drive.
   - [ ] Confirm simultaneous RX/TX peripheral and DMA feasibility with
     ESP-IDF on the C3. Obtain permission before flashing another image.
2. **Power and display first**
   - [ ] Use current limiting; verify rails, reset, idle draw and backlight.
     Check color bars, RGB565 byte order, circular clipping and physical
     rotation. Exercise all six states and both views. Confirm the listening
     indicator precedes any capture and a failed display inhibits capture.
   - [ ] For bedtime, verify actual backlight and ring extinction (black
     pixels alone are insufficient), continued input and playback, local wake
     while offline, and wake-to-visible latency before PTT enables RX. Release
     before wake completes must not start capture. Check for flashes on reconnect.
3. **Microphones, output disabled**
   - [ ] Check the maintained cutoff at reset and mid-press. Verify neither
     mic can send audio while muted, no stale buffers, no unmute auto-start.
   - [ ] With a controlled tone near each port, test left alone, then right
     alone. Inspect BCLK, WS, slot polarity, bit offset, signed sample packing
     and unused-slot release. Measure RMS, noise floor and clipping separately.
   - [ ] Run both on a common clock. Confirm channel identity and crosstalk.
     Use an equidistant impulse train to measure channel lag in samples, gain
     mismatch and drift over time. Do not infer beamforming from stereo.
4. **Speaker alone, capture off**
   - [ ] Verify amplifier clocks/format and shutdown before enabling output.
     Start at minimum gain with a short synthetic tone and matched load.
     Measure clipping, supply droop, temperature and stop-to-silence delay.
     Check interrupt, mute, disconnect and reconnect with full DMA buffers.
5. **Simultaneous bench test only**
   - [ ] Verify RX/TX clock compatibility on a logic analyzer under display
     load. Measure skew, overruns, underruns, drift and channel alignment.
   - [ ] In the assembled enclosure, compare each mic's baseline to playback
     at several levels. Measure leakage, echo delay, residual echo and
     clipping with chirps and a second independent source. Check feedback
     and false triggering. Decide on isolation or echo control from results.
   - [ ] Check the WAIT → LISTENING transition after interruption and normal
     drain. Measure residual echo after the proposed 120 ms guard and how
     much of an immediate response is lost. Verify no pre-wake DMA samples
     enter the first block and releasing during WAIT submits nothing.
   - [ ] Interrupt during playback, measure actual acoustic silence latency
     including DMA and amplifier, inject late frames and reconnect. Verify
     no replay, no duplicate submission, no chat cancellation. Retain PTT
     until a separate hands-free evaluation and consent.
