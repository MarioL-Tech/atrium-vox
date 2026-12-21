# Hardware bring-up

The [bare-board USB probe](native.md) passed on the ESP32-C3 SuperMini.
The following peripheral checks remain outstanding.

Stop at any failed check. Record the board revision, instruments, settings,
numerical results and pass criteria for each stage. Use synthetic test signals
and transient measurements, not speech. Ask before flashing, recording speech,
contacting services or modifying other repositories. No hands-free claim.

1. **Unpowered review**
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
   - [ ] Interrupt during playback, measure actual acoustic silence latency
     including DMA and amplifier, inject late frames and reconnect. Verify
     no replay, no duplicate submission, no chat cancellation. Retain PTT
     until a separate hands-free evaluation and consent.
