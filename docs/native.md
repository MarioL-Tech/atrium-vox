# ESP32-C3 USB diagnostic target

This is a USB-only diagnostic for the bare SuperMini. The ROM identified
an ESP32-C3 v0.4 with embedded 4 MiB XMC flash and USB Serial/JTAG.
The silicon revision is not a PCB revision. Do not infer the available current
on the 5 V pin from these results.

## Verified build

The diagnostic target cross-compiled with ESP-IDF **v5.5.7**, Espressif
RISC-V GCC **14.4.0** (esp-14.4.0_20261030), Python 3.13, CMake 4.1.6
and Ninja 1.13.2. The build had no network or access to the board. The SDK
warned about missing optional ROM debug symbols for GDB. The separate
on-board test below used the resulting images.

| Output | Measured size |
| --- | ---: |
| Bootloader, limit 32,768 bytes | 20,960 bytes |
| Application binary including padding | 154,704 bytes |
| Remaining in **one** 2,031,616-byte slot | 1,876,912 bytes |
| IDF DRAM usage, including RAM-resident code | 57,082 of 321,296 bytes |
| Static probe object (included above, from ELF symbol) | 7,136 bytes |

Both images identify chip ID 5, accept revision v0.4 and have valid
checksums and appended digests. The generated partition offsets match the
CSV. This demonstrates that the **probe** fits. IDF's linker report is
not runtime free heap or a projection for Wi-Fi, display and I²S drivers.

## Build

From the repository root, with a host C++17 compiler, Python 3 and Node.js
(for the simulated USB pairing test):

```sh
bash build-c3.sh test
```

This checks the CSV layout and runs the same synthetic smoke test on the host.
It does **not** compile ESP-IDF or measure the C3. For the native build, use
an activated ESP-IDF 5.5.7 environment with the C3 RISC-V toolchain, CMake,
Ninja and IDF Python dependencies:

```sh
bash build-c3.sh
```

The board does not need to be attached. The wrapper disables the component
manager and requests only build and size operations. Output and generated
sdkconfig belong under `build/esp32c3/`. Use a fresh output directory when
changing defaults; an existing sdkconfig overrides them. The checker compares
the generated partition records to the CSV and checks the manifest offsets,
chip ID, byte limits and appended digests. These are structural and integrity
checks, not signature validation.

## Bare-board result

After an approved flash, esptool 5.2.0 verified all four written regions.
The first RTS reset left the USB flasher stub running. A watchdog reset
started the app without rewriting flash. Repeated USB reports showed
`layout=OK synthetic=PASS pixels=8c6c7122`. The host probe produced the
same pixel checksum.

| Runtime measurement | Bytes |
| --- | ---: |
| Probe object | 7,136 |
| Free 8-bit heap | 324,128 |
| Minimum free 8-bit heap | 324,048 |
| Largest internal DMA-capable allocation | 188,416 |
| Main task minimum free stack | 5,564 |

These are overlapping measurements, not additive memory pools. The probe
runs once per boot and repeats its report; it is not a continuous load test.

## What the probe does

- Use the integrated USB Serial/JTAG console. No external GPIO, SPI, I²S,
  Wi-Fi, Bluetooth, speaker or microphone driver is started by the app.
- Exercise muted input rejection, a synthetic Actuarius turn, interruption,
  queue disposal, reconnect and rejection of a stale frame. Draw the six
  states in eight-row strips into a checksum, not a physical display.
- Return to disconnected and muted. Print a status line every five seconds,
  with chip revision, reset reason, configured flash size, partition check,
  synthetic result, heap, largest internal DMA block and stack low-water mark.
  The pixel checksum is diagnostic only; target math can differ from host math.
- This is not a real communications session or a duplex workload. A passing
  report does not mean the display works or Wi-Fi and audio will fit.

## Partition plan

The first 0x9000 bytes cover the bootloader and partition table. NVS, OTA
metadata and PHY reservations bring the first application to 0x10000.
Two equal 0x1f0000-byte slots start at 0x10000 and 0x200000, with 64 KiB left
at the end. There is no factory slot. This reserves space for future A/B
updates; no OTA delivery, rollback or authenticated updater is implemented.
A future flash would change existing contents. Obtain explicit permission
before any erase, flash or reset.
