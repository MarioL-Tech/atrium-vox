# Can Vox fit on a SuperMini?

**The USB probe and Wi-Fi prototype fit separately; the full device remains
unverified.** The [onboarding image with Studio](onboarding.md#esp32-c3-build-measurements)
uses 36.43% of one application slot and 33.41% of linker-reported DRAM. The
smaller [USB diagnostic](native.md) used 154,704 bytes in one 2,031,616-byte slot
and reported 57,082 bytes of DRAM usage. Read-only ROM diagnostics identified the connected
ESP32-C3 SuperMini as revision v0.4 with 4 MiB embedded XMC flash, a 40 MHz
crystal and native USB Serial/JTAG. This does not verify board power routing. The
[ESP32-C3 datasheet](https://www.espressif.com/sites/default/files/documentation/esp32-c3_datasheet_en.pdf)
lists 400 KiB of SRAM, including 16 KiB for cache. The application cannot
allocate the entire remainder. Confirm board routing and usable heap under
load; don't budget external PSRAM by default.

The optional [HTTPS LAN build](lan.md) uses 846,256 bytes of flash and
110,614 bytes of linker-reported DRAM. Compared with the setup build, this
adds 106,112 bytes of flash and 3,266 bytes of DRAM. Runtime TLS buffers
and task stacks must still be measured on the board.

The [signed OTA prototype](ota.md#esp32-c3-test-builds) uses 42.23% of
one application slot and 34.50% of linker-reported DRAM. Its update
package adds 128 bytes that are not written into the application slot.

## Split by responsibility

| Location | Intended work |
| --- | --- |
| Vox | PTT and privacy state, small audio buffers, local cutoff, animations, clocks, timers, simple settings and retry scheduling |
| Browser | Studio layout, preview and settings editor; static files can stay off the board |
| Trusted services, not connected | Model inference, calendar, mail, home events, private delivery, intercom routing and TV |
| Still open | Speech recognition, synthesis, codec, echo control, transport, pairing and update implementation |

The SDL window, eSpeak NG fixture, browser playground and desktop file parser
are **not firmware dependencies**. There is no reason to put a browser engine
or the live assistant model on the microcontroller.

## Memory evidence

Run `bash build.sh test`. Example GCC 15 x86-64 results, not ESP linker sizes:

| Item | Bytes | Basis |
| --- | ---: | --- |
| Vox object | 3,256 | Host sizeof including output queue and optional capture gate pointer |
| Capture16 gate | 48 | Includes speaker settling state; excludes receiver, driver buffers and temporary 640 B mono block |
| Optional Activity16 | 1,976 | Host size including up to three 640 B blocks from the current listening epoch |
| Output | 2,912 | Already in Vox; includes 3 × 960 B synthetic PCM payloads |
| Mock + peak meter | 112 | Host fixtures only |
| Full 240 × 240 RGB565 buffer | 115,200 | Desktop preview, 112.5 KiB |
| One 240 × 8 RGB565 strip | 3,840 | Pixel storage only, alternative to full buffer |
| Two strips | 7,680 | Possible ping-pong transfer, not measured DMA |
| One 20 ms I²S direction | 2,560 | 16,000 × 0.020 × 2 slots × 4 bytes, illustrative |
| Playback16 sink base | 2,704 | Host size including one 2,560 B staging block and 128 B filter history, excluding driver DMA |
| Four such blocks in each direction | 20,480 | Example only, excludes descriptors and alignment |

The 16 kHz wire proposal is **not** the simulator's 24 kHz mono format.
The [host-tested converter](voice-draft1.md) uses 20,480 fixed-point
multiply-accumulates per 20 ms block. Measure execution time with the
display and Wi-Fi active before relying on it. The sizes above omit the
radio, TCP/IP, TLS, RTOS stacks, libraries, DMA, capture, device drivers and
allocator overhead. The desktop executable size does not predict flash use.

`firmware/display/strips.hpp` renders into caller-owned scratch memory.
The tests compare each strip with a full frame, including PTT, processing,
waveform, nightstand and dark mode. It repeats scene computation 30 times
per frame. At 20 frames/s, a full refresh needs 2,304,000 bytes/s of pixel
traffic before overhead. Benchmark this trade-off before choosing it over
dirty regions or a single frame buffer.

## Gates for a real build

1. Build the [ESP-IDF diagnostic target](native.md) without peripherals.
   Resolve the [wiring plan](wiring.md) before adding hardware drivers.
2. Check the linker map and partition table. For example, on **confirmed**
   4 MiB flash, two equal A/B images must each be **smaller than 2 MiB** even
   before allowing for bootloader, metadata, NVS, settings and other partitions.
   Require a signed image to fit the smaller slot with growth margin.
3. Measure minimum free heap, largest DMA-capable allocation, task stack
   high-water marks and underruns during simultaneous display, network
   handshake/retry and duplex audio. Check interrupt-to-silence latency.
4. Only after approval, test real authenticated update, trial boot, failed
   self-test, reset and recovery on hardware. Studio's rollback is an
   in-memory demonstration, not a bootloader or a signature check.

Measure on the C3 SuperMini. If the measured build fails, first
reduce display work and move optional processing off-device before considering
a different board.
