# Pin verification — no wiring authorized

No schematic, measured net list or verified physical board pinout is present.
Every GPIO and connector position remains **unknown**. These are functions to
check, not instructions to connect. No pin numbers are compiled into the core.

| Endpoint | Signals to identify | MCU GPIO / net | Verification needed |
| --- | --- | --- | --- |
| Board | Input, regulator output, ground, USB | TBD | Supply path, backfeed and current limits |
| Display | Supply, ground, backlight, bus | TBD | Header labels and logic levels; if SPI check SCK, MOSI, CS, D/C, reset and any readback or BL control |
| Left INMP441 | VDD, GND, SCK/BCLK, WS, SD, L/R | TBD | Physical left port, slot strap, data line |
| Right INMP441 | VDD, GND, SCK/BCLK, WS, SD, L/R | TBD | Physical right port, opposite slot, data line |
| Amplifier | Supply, ground, audio input, enable/mute | TBD | Interface unknown; check data direction, clock requirements and safe reset state |
| Speaker | Amplifier output pair only | No GPIO; terminals TBD | Match nominal load; don't ground either side of a bridge output |
| Push-to-talk | Momentary input | TBD | Debounce, bias, boot and held-button behavior |
| Microphone mute | Maintained hardware cutoff plus state sense | TBD | Default muted on reset, open wire or uncertain sense; independent of software |

Check boot straps, flash, USB/debug pins, input/output capability, exposed pins
and peripheral routing against the exact board. Record connector position,
GPIO, polarity, voltage, evidence and continuity result before assigning any.
Confirm hardware mute blocks **both** microphones without phantom powering via
clock/data lines. In a shared-clock design it must not inadvertently drive
another device. Sense the maintained state before accepting PTT; discard
in-progress input and require a fresh press after unmute.

For a proposed common I²S clock, verify matching WS polarity, one-bit delay,
slot width and sample rate on both ends. Two 32-bit slots imply BCLK = 64 ×
sample rate. A shared SD line is only an option after proving opposite slot
selection and high impedance in the unused slot on both actual modules.
Check if RX and TX can run concurrently with the available clock domains,
DMA and display traffic. The simulator's 24 kHz fixture is **not** a bus choice.
