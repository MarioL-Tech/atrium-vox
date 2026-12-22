# Proposed wiring · Atrium-Vox

> **Unverified wiring, not a soldering guide.** The owner confirmed the
> ESP32-C3 SuperMini. The CAD references a 240 × 240 GC9A01 SPI display.
> The amplifier photo shows a
> MAX98357A breakout. Physical board revisions, header positions, voltages and
> load ratings still need confirmation. Do not apply this map to an S3 or
> another SuperMini variant. No GPIO numbers are compiled into the firmware.

[![Proposed GPIO and power connections for the display, microphones, amplifier and speaker](wiring.svg)](wiring.svg)

[Open the full-size wiring diagram](wiring.svg). Read by **signal label**,
not physical position. Dots join nets. The same rail name means a common
connection. Asterisks mark checks below, not verified connections.

## Power from one USB-C cable

Only the SuperMini gets a USB-C cable. The amplifier would draw from the
board's **5V header**, not a GPIO, the 3V3 regulator or a second USB connection.

| SuperMini rail | Proposed destinations | Required check |
| --- | --- | --- |
| USB-C | Board input only | Confirm 5 V source, cable, negotiated/advertised current and total load |
| 5V * | MAX98357A VIN | Verify USB VBUS reaches this pin in the output direction and the connector, protection devices and traces can sustain peak current |
| 3V3 | Both INMP441 VDD, right L/R, display VCC * | Check regulator headroom including radio and backlight peaks; verify display supply and 3.3 V logic compatibility |
| GND | Display, both mics, left L/R and amplifier GND | Common return; neither speaker lead belongs here |

A 5 V / 2 A supply is a **candidate**, not proof the board can pass 2 A.
If the board's output rating or voltage drop cannot be verified, leave
amplifier VIN disconnected. Do not backfeed USB or bypass board protection.
Follow the actual module specifications for local supply decoupling.

## Proposed GPIO map

Directions are relative to the ESP32. The microphone **SD** pins carry data;
the amplifier **SD** pin is a control input and must not join that net.

| GPIO | Direction | Destination | Function |
| --- | --- | --- | --- |
| GPIO 0 | Out | Left WS, right WS, amp LRC | Shared I²S word select |
| GPIO 1 | Out | Left SCK, right SCK, amp BCLK | Shared I²S bit clock |
| GPIO 2 | — | Unconnected | Reserve boot strap |
| GPIO 3 | In | Left SD and right SD * | Stereo microphone data |
| GPIO 4 | Out | Amp DIN | Playback data, separate from mic SD |
| GPIO 5 | Out | Display RES / RST | Reset |
| GPIO 6 | Out | Display SCL / CLK | SPI clock |
| GPIO 7 | Out | Display SDA / MOSI | SPI write data, not I²C |
| GPIO 8 | — | Unconnected | Reserve strap and possible onboard LED |
| GPIO 9 | — | Unconnected | Reserve strap and BOOT button |
| GPIO 10 | Out | Display CS | SPI chip select |
| GPIO 20 | Out | Display BL / BLK * | Optional logic-level brightness control |
| GPIO 21 | Out | Display DC | Data / command select |

### Display

This proposal assumes a write-only four-wire SPI module. Verify the header
against the actual PCB, including whether BL is present. **Never power raw
backlight LEDs from GPIO 20.** Leave BL disconnected until its logic level,
polarity and current are known. A black frame alone may not extinguish the
backlight. GPIO 20/21 normally serve UART0 RX/TX. Do not attach UART devices;
check reset-time TX activity while CS is inactive and verify the display
does not interfere with boot. Disabling application logging does not silence
all ROM boot messages.

### Both INMP441 microphones

| Mic pin | Left module | Right module |
| --- | --- | --- |
| VDD | 3V3 | 3V3 |
| GND | GND | GND |
| L/R | GND (left slot) | 3V3 (right slot) |
| WS | GPIO 0 | GPIO 0 |
| SCK | GPIO 1 | GPIO 1 |
| SD * | GPIO 3 | GPIO 3 |

Test each mic separately first. **Do not join the two SD outputs** until
opposite slot assignment and high impedance during the unused slot are
confirmed on both modules. Check the datasheet and breakout for SD pull-down
requirements. Verify the physical left and right channels with a test tone.

### MAX98357A and SPK 312815

| Breakout label | Proposed connection |
| --- | --- |
| LRC | GPIO 0 |
| BCLK | GPIO 1 |
| DIN | GPIO 4 |
| GAIN | No external connection if the default gain is suitable; start at low digital volume |
| SD / SD_MODE (looks like SU in photo) | Confirm marking, onboard bias, channel selection and startup state before leaving open. No shutdown GPIO allocated |
| GND | Common GND |
| VIN * | Verified 5V header output only |
| OUT− | Speaker − only |
| OUT+ | Speaker + only |

The output is bridge-driven. **Never connect either speaker terminal to GND,
a power rail or GPIO.** Confirm the speaker's nominal impedance and compatible
amplifier output power before attaching it. The 3 W marking is not impedance.
Verify that the selected playback slot reaches the amp; a mono test can use
identical samples in both slots.

## Proposed I²S bench settings

| Parameter | Candidate |
| --- | --- |
| Clock source | ESP32 master; common BCLK and WS for RX and TX |
| Format | Standard I²S, one-bit delay, two 32-bit slots, 24-bit mic data |
| WS | 16 kHz; low = left, high = right |
| BCLK | 16,000 × 2 × 32 = 1,024,000 Hz (1.024 MHz) |

These are starting values, not a measured result. Inspect the clocks,
slot timing, data alignment and concurrent RX/TX support before attempting
full duplex. The [desktop converter](voice-draft1.md) tests the mapping
from 24 kHz mono to these logical slots, not the physical bus or DMA layout.
Follow the [bring-up checklist](bring-up.md) for output, leakage and echo tests.

## Pin budget and remaining blockers

Of 13 assumed exposed GPIOs, 10 are allocated including BL, and 3 reserved.
There are **no unrestricted spares** in this plan. Vox has no user button.
Do not wire BOOT as a setup or push-to-talk control. Independent mute for
both microphones and its state sense remain unresolved.
Keyboard simulation is not hardware mute. Keep real capture disabled until
these requirements and the [BOM checks](../hardware/BOM.md) are resolved.

Check boot straps, flash, USB/debug pins, input/output capability, exposed pins
and peripheral routing against the exact board. Record connector position,
GPIO, polarity, voltage, evidence and continuity result before assigning any.
Confirm hardware mute blocks **both** microphones without phantom powering via
clock/data lines. In a shared-clock design it must not inadvertently drive
another device. Sense the maintained state before accepting capture; discard
in-progress input and require fresh authorization after unmute.

Verify the mute idle level, debounce and maintained-state behavior.
Reset, open-wire or uncertain mute sense must fail muted.
