# Wi-Fi onboarding prototype

**Initial setup tested on an ESP32-C3 SuperMini.** This is a separate application
from the USB diagnostic, not an update to a running device. It does not include
the animated companion, microphone, LAN server, mDNS or OTA. No external
components, user accounts, cloud endpoint or compiled-in Wi-Fi credentials.
USB status and access to the device-hosted Studio editor have been verified
on hardware. Persistence of edited preferences across power loss is unverified.

## Phone-only setup preview (not installed on Release 5)

Run `bash build.sh onboarding` then `./build/onboarding` in the checkout.
This optional desktop target needs C++17, pkg-config, SDL2, Mbed TLS 3.6
and ZXing-C++ with reader and writer support (tested with 2.3 and 3.1).
The phone, Wi-Fi join, flash storage and HTTP requests are **simulated**.
No AP or server starts. Do not join networks or enter real credentials
using demo codes; the addresses are examples and may belong to other
devices on your network.

There is no user button on Vox. The keys below stand in for phone,
power and network events, not controls on the enclosure.

1. On a confirmed blank device with a working display, setup starts
   automatically. Scan the temporary WPA2 QR (fresh 128-bit password).
   **Enter** simulates the phone joining. The isolated setup-page QR
   replaces it. Both screens share one five-minute deadline.
2. **Enter** simulates the phone submitting Wi-Fi settings with explicit
   HTTPS Studio consent. **W** submits Wi-Fi only (the default without
   consent). The optional final field `&studio=1` is a demo extension,
   not part of the installed USB setup form. **Enter** simulates IPv4
   success, **F** failure. Only successful trials save a profile.
3. With consent, rejoin home Wi-Fi on the phone. The display cycles through
   the Studio address QR (8 seconds), full SHA-256 leaf fingerprint (16)
   and one-time code (16). The entire invitation expires after two minutes
   or five failed attempts. Compare the fingerprint with the browser's
   certificate viewer before entering the code. Stop if unavailable or
   different. Never bypass a TLS warning. **Enter** on the code screen
   simulates successful redemption; the eyes return after three seconds.
4. **R** simulates a restart. Saved Wi-Fi skips setup, including after
   incomplete pairing. **O** toggles router availability without opening
   the AP. **I** simulates a paired Studio administrator requesting another
   invitation. No voice command can create or redeem one. If all sessions
   are lost, recovery still requires USB.

Losing window focus cancels the demo flow. **Esc** exits. The host test
decodes the rendered 240×240 screens and checks display loss, consent,
invalid forms, expiry, failure, address changes, repeated pairing and replay.

The [controller](../firmware/esp32c3/main/standalone.hpp) and
[round-screen renderer](../firmware/display/onboarding.hpp) are portable;
[the demo platform](../sim/setup_demo.hpp) is not an ESP driver. Hardware
integration still needs a verified display and phone consent form, a bounded
embedded QR encoder, radio event handling, certificate/address validation
and shared authorization with the actual HTTPS session handler. Never
enable the AP when the display cannot securely present the password.
The installed USB and paired-browser paths are unchanged.

## Offline development

- `bash build-c3.sh test`: host C++17, Node.js and Python; simulated USB,
  form parser and save gate, no board access.
- `bash build-c3.sh setup`: build only in an activated ESP-IDF 5.5.7 environment
  as in [native.md](native.md). Separate `build/esp32c3-setup/` and
  `vox_setup.bin`; never reuse the diagnostic sdkconfig. Default
  `bash build-c3.sh` still builds the probe.
- The USB pairing page is `web/pair.html` plus `web/pair.js` on a trusted
  desktop. The much smaller Wi-Fi form in `firmware/esp32c3/main/setup.html`
  is embedded in the setup image. Neither requires external assets.

## ESP32-C3 build measurements

ESP-IDF 5.5.7 and RISC-V GCC 14.4.0 with the dedicated setup defaults:

| Resource | Used (bytes) | Remaining (bytes) |
| --- | ---: | ---: |
| Bootloader before partition table | 13,024 | 19,744 |
| Application in one 2,031,616-byte slot | 740,144 | 1,291,472 |
| Linker-reported DRAM (includes RAM code) | 107,348 | 213,948 |

The original onboarding build used 731,808 bytes of flash and 107,332 bytes
of DRAM. USB status and Studio added 8,336 and 16 bytes respectively.
The image checker verifies the embedded setup form, Studio HTML and script
against their source files. The other app slot
is reserved, not spillover space. The DRAM figure is **not** free heap:
Wi-Fi, DHCP, USB and HTTP tasks allocate additional memory at runtime.
The image and bootloader passed offline chip, checksum and digest checks.
The partition table matched the USB diagnostic byte for byte. This does
not verify radio operation, storage recovery or pairing on the hardware.

## Hardware result (original onboarding build)

The flash tool verified all four written regions. The tester confirmed USB
pairing, joining the temporary network, loading the embedded form and a
successful test-and-save. This first join does not establish that the saved
profile reloads after power loss. No network identifiers or credentials
are needed in a test report.

## Studio firmware hardware result

The application-only flash verified at 0x10000. After a watchdog reset,
two USB status queries returned ONLINE without re-entering credentials.
This confirms the original saved profile loaded and Wi-Fi acquired IPv4.
Free 8-bit heap was 215,440–215,476 bytes, minimum 212,716 bytes, before
opening Studio. This is not a power-loss test or a measurement under load.

## Check Wi-Fi and edit preferences (new firmware only)

Open `web/pair.html` in Chromium. Select **Check Wi-Fi** and the board
after a cold boot. This does not start the AP, reset Wi-Fi or save settings.
The USB reply uses a fresh request nonce and reports only profile/connection
state, current free 8-bit heap and its minimum since boot. **Connected**
requires a station IP, not internet access. Retry after 30 seconds if still
joining. A timeout on the original firmware is expected, not evidence that
the router rejected the board.

**Open Studio** requires a saved profile. It temporarily disconnects the
station, starts the same five-minute WPA2 setup network as below and serves
the editor at `http://192.168.4.1/`. It does not expose a server on the
home network. Preview color and brightness and store the device name,
appearance, volume, app choices and agent permissions. These are stored
preferences, not working display, audio or agent drivers. The Studio API
does not return or accept Wi-Fi credentials. Save closes the editor and
starts reconnecting. Confirm the result over USB, then check Wi-Fi again.

The new firmware reads the original 124-byte NVS profile without rewriting
it on boot. A successful setup or Studio save writes a 136-byte record
including the new preferences. **The original onboarding firmware cannot
read the extended record.** Do not downgrade after saving. Physical migration
and cold-boot recovery still need testing.

## Setup flow

1. With setup firmware installed and a direct USB data cable, close serial
   monitors and open the local pairing page in a Web Serial capable Chromium
   browser. Choose **Set up Wi-Fi** and select only your own board. No setup network is offered at
   factory boot until the local USB command arrives. **Physical USB access
   is administrative access.** Do not grant untrusted sites serial access.
2. The browser generates a fresh 128-bit random password, sends it via USB
   and displays it only after the board signals ready. Do not share the screen.
   On another device or the same computer, join **Atrium-Vox-Setup** using it.
   The WPA2 setup AP allows one station for up to five minutes. Forget it on
   the client afterwards; the password changes every time.
3. Stay on that Wi-Fi without internet. Open **http://192.168.4.1/** directly.
   The form requires the matching Host and POST Origin. No captive DNS,
   automatic scans or LAN listener. Enter the exact SSID (1–32 bytes),
   printable ASCII WPA2 Personal passphrase (8–63 characters), companion
   name and brightness. The latter two settings are reserved for later UI use.
4. Submitting closes the temporary network and HTTP server before testing
   station mode. Watch the USB page for the result. Obtaining an IPv4 address
   within 20 seconds is the save criterion, **not** proof of internet access.
   Failed joins and timeouts preserve the previous saved profile. A saved
   station profile is retried at boot and periodically after disconnect.
   Pair again over USB to replace it. Storage errors require investigation;
   the firmware does not automatically erase NVS.

## Privacy and validation boundary

HTTP here relies on the isolated WPA2 link, not TLS. Use disposable lab
credentials for validation. The Wi-Fi driver uses RAM storage; a successful
profile including the passphrase is saved as one **unencrypted** NVS blob.
Do not publish flash dumps. Replacing the app or profile does not securely
erase old credentials. No password, SSID, device ID or request body belongs
in logs, issue reports, test fixtures or screenshots. Review encrypted storage,
reset and ownership transfer before real deployment.

Remaining hardware checks: USB reconnect, AP expiry, rejected foreign
origins, wrong password with previous-profile recovery, cold boot using the
saved profile, disconnect recovery, Studio save and reload, no HTTP access on the
LAN, and free heap under Wi-Fi load. Hardware/network
tests are separate from builds and require permission.
