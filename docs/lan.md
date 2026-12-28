# Local HTTPS Studio (experimental)

**Initial browser access confirmed on ESP32-C3.** Neither the USB
diagnostic nor the regular setup image starts this service. Do not expose a device to the internet,
forward ports or use it on an untrusted network.

## Intended use

**Keep the affected R6 display assembly off.** The [display hold](ota.md#optional-seven-pin-display)
overrides the instructions below.

**During a [wireless update](ota.md#keep-usb-changes-separate-from-wireless-updates),**
do not use USB setup, temporary USB Studio or routine LAN changes until
the outcome is known and any restart and trial are complete. USB changes
do not cancel an upload. A missing reply means **unknown**, not failure.
Urgent revocation is a separate safety decision.

1. Configure Wi-Fi using [USB setup](onboarding.md). On a private IPv4 LAN
   with the LAN firmware installed, open the trusted local `web/pair.html`
   in Chromium. For first use select **Local Wi-Fi access → Enable / replace
   LAN identity**. Skip this if already enrolled. Replacing the identity
   changes the certificate and revokes all paired browsers.
2. Select **Pair a browser**. Compare **all 32 bytes** of the USB SHA-256
   fingerprint with the browser's own certificate viewer at **https://vox.local/**.
   This certificate is self-signed. Never trust a fingerprint from the site
   itself. If unavailable, changed unexpectedly or different, stop. Use
   temporary USB Studio only outside an update. Do not disable browser TLS checks.
3. On the verified site enter the single-use code, or on a USB-connected
   desktop choose **Pair with USB** to transfer a fresh code automatically.
   Only grant serial access to trusted pages. A new request replaces the
   previous invitation. Codes expire after two minutes or five failed attempts.
4. Only pair private browsers: each can save preferences, invite other
   browsers and, on OTA builds, install signed updates. Reopening Studio
   signs you in automatically. Use
   **Forget this browser** to revoke this session before clearing cookies.
   Lost a device? **Disable LAN** via USB to stop HTTPS and revoke all sessions.
   Starting Wi-Fi setup also revokes LAN access, even if setup times out.
5. The status panel polls every five seconds while visible, showing uptime,
   Wi-Fi signal, heap statistics and firmware information. Polling pauses
   during installation.

Release 3 removes bearer-key login. No owner key needs to be saved. Earlier
firmware can still accept a previous key after rollback; if one was disclosed,
replace the LAN identity via USB and verify the new certificate. Use matching
versions of the USB setup page and firmware.

## Check what Save included

Finish editing before **Save to device** and wait for the result. Save sends
one snapshot. If you change Actuarius from Full to Off while saving or after
success, that save still contains Full. These are stored preferences, not
live agent permissions or a way to revoke browser access.

The development editor accepts success only for HTTP 200 and the complete
reply for this mode: exactly `Saved.` on LAN or
`Saved. The device will reconnect to Wi-Fi.` in temporary USB Studio.

The editor shows **Earlier choices saved. Later edits not saved.**
when the form differs from the successful submission. Older versions can
still say **Saved to device** beside later edits. The receipt is not a fresh
read from the device. Later edits are not sent automatically. On LAN, review
remaining edits before deliberately saving again. In temporary USB Studio,
the original save ends the setup session and starts Wi-Fi reconnection;
later edits on the page do not change that result.

**Submitted settings rejected** means HTTP 400 with the complete reply
`Invalid settings. Return to setup and check lengths and characters.`
The device rejected this submission before writing the profile. It may
have received only part of the request. Check all current choices,
including edits made while waiting. If Save is available, correct the
settings and deliberately save the choices you want. Nothing is resent
automatically.

For HTTP 200 or 400 the editor waits for the reply to finish. A lost,
broken or unexpected reply, a storage error (HTTP 500) or another
uncertain outcome leaves **Settings save unconfirmed** and Save disabled.
A storage error can follow a write. Studio loads the current settings
from device memory (RAM), not a fresh read of persistent storage. Even
after a reload, seeing the old or new values does not prove what was
stored. Temporary Studio can also reconnect to Wi-Fi after expiry.

If Save is unconfirmed or conflicts, check any separate [upload result](ota.md)
under **Firmware** first. **Do not resend or start another USB action to
find out what happened.** When safe to reopen Studio, review the current
choices before making another change.

The existing USB page can report `READY → UPDATED` for temporary Studio or
`READY → TESTING → SAVED` for Wi-Fi setup. These lines have no request ID.
Even in the expected order, a delayed report can belong to an earlier
request. It cannot resolve an uncertain Save. A Wi-Fi connection does not
confirm which settings were saved either.

## Pairing without a connected PC (release 5)

After one browser is paired, use **Pair another device → Show one-time code**
on that browser. Compare the SHA-256 fingerprint in the second browser's
certificate viewer before entering the code. If verification isn't possible,
stop. Both devices must be on the local network. The new browser gets full
Studio rights, including inviting other browsers. No account or PC relay is
required. Bookmark the verified address on the new device. The ESP32 can
run from a USB power supply instead of a computer on the same saved Wi-Fi.

The invitation replaces any outstanding code. It expires on redemption,
after five failures or two minutes, or when a paired browser is forgotten.
Hiding the code clears the view, not the invitation. If all paired sessions
are lost, USB is still needed. There is no open pairing network.

In the main SDL simulator **Backspace** toggles an inert pairing illustration.
It does not represent a hardware button. The separate [buttonless demo](onboarding.md)
models first boot and a paired administrator requesting an invitation.
Never put an authentication code in a URL.

## Linux desktop access without browser mDNS

With the board connected over USB, run `python3 web/vox_studio.py --enroll`
from the repository. Requires Python 3, Linux serial access, NSS certutil
and an existing user Chromium NSS database. The helper requests a new USB
invitation (invalidating previous codes), compares the exact HTTPS leaf
with the USB fingerprint, verifies the hostname and validity, then trusts
that leaf as an SSL peer, **not** a CA. This affects browsers sharing the
user database, not just the Studio profile. Remove obsolete entries named
`Vox Studio USB …` in the browser's certificate manager after replacement.

Run `python3 web/vox_studio.py` subsequently. A dedicated Helium/Chromium
profile maps vox.local to the verified address without changing system DNS.
The profile, address and pin live under ignored `private/studio/`. Use
`--check` to skip launching. Close the window and repeat USB enrollment
if the IP or certificate changes. Release 3 needs working OS mDNS only
for enrollment. The newer USB reply supplies the IP directly.

Newly issued firmware certificates include both vox.local and the current
private IPv4 address. To use a numeric HTTPS URL after upgrading, replace
the LAN identity once, repeat USB trust enrollment and pair again. The two
origins have separate browser cookies. A DHCP reservation is recommended:
if the address changes, the old certificate still works with the mapped
hostname but not the new numeric URL. Never bypass a certificate warning.

## Boundaries

- No LAN listener until explicit enrollment. The device retains its TLS
  identity and the SHA-256 verifier of a random 128-bit key across boots.
  No shared certificate, service account or compiled-in password. NVS is
  still unencrypted, including the TLS private key and Wi-Fi profile.
- mDNS is discovery, not authentication. One device named `vox.local` per
  subnet; the client must support multicast DNS. Client isolation, VPNs and
  name conflicts can prevent discovery. No insecure HTTP fallback.
- HTTPS port 443 serves a public static login shell and script. Both reads
  and writes of settings require a paired browser and a custom request header.
  Writes also require the exact HTTPS origin. LAN routes check hostname and
  private IPv4 subnet. These checks do not replace TLS identity verification.
- A USB or paired-browser invitation authorizes one HTTPS exchange. The browser receives a
  random 128-bit Secure, HttpOnly, SameSite=Strict, host-only cookie. Only
  hashes are retained on the board, in four rotating slots. The fifth
  pairing replaces the first. The browser expires the cookie after 30 days;
  the board has no trusted wall clock and does not enforce that expiry.
  A copied credential remains valid until revoked or overwritten.
- No microphone, agents or remote shell. The regular LAN
  build has no firmware flashing endpoint. Only the separate
  [signed OTA prototype](ota.md) adds one.
  Do not publish flash dumps, owner keys, pairing screenshots or private profiles.

## Validation

Run `bash build-c3.sh test` and `bash build-c3.sh lan-test` (host C++17,
Node, Python, pkg-config and Mbed TLS 3.6 with X.509 writer support).
The latter generates disposable identities in memory and checks the key
pair, hostname, access policy and rejection of incorrect tokens.

The verified build used ESP-IDF 5.5.7, Espressif RISC-V GCC 14.4.0 and
`components/mdns` from Espressif esp-protocols tag `mdns-v1.16.1`
(commit `890f820c0d7768fe561adc9d3e39591a160d86b6`). Set
`VOX_MDNS_DIR` to an absolute directory ending in
`/mdns` and run `bash build-c3.sh lan`. The wrapper does not download the
component or flash hardware. Output belongs under `build/esp32c3-lan/`.

The original LAN application including all three embedded web assets used 846,256 bytes
of a 2,031,616-byte slot (41.65%), leaving 1,185,360 bytes. The linker
reported 110,614 of 321,296 DRAM bytes (34.43%). This is not a measurement
of heap during TLS or mDNS. The bootloader and application passed offline
checksum and digest checks. The partition table matches the USB diagnostic.
The mDNS console, browsing and predefined AP interface are disabled.

An application-only flash at 0x10000 passed hash verification. After reset,
two USB status checks confirmed IPv4 connectivity with the existing profile.
Before LAN enrollment, free heap was 203,384 bytes and the lowest reported
minimum was 198,044 bytes.

The tester reported that opening `https://vox.local/` worked after USB
enrollment. This confirms initial browser access, not an independent check
of certificate trust, owner-key rotation, authenticated settings saves,
reconnection after power loss or heap under load.

Release 3: USB invitation confirmed on the board after trial validation.
After a further watchdog reset, USB reported offline for over a minute
before reconnecting at roughly 90 seconds. Cause unknown. Isolated Chromium
at 360 and 1280 pixels exercised both pairing paths, remembered access,
diagnostics, settings, signed-upload UI and forgetting against a simulated
HTTPS device, not the physical board.

Release 4 on the physical board: after USB identity replacement, the leaf
matched the USB fingerprint and contained both the hostname and current
IPv4 address. A USB-paired HTTPS client read firmware and diagnostics at
the numeric origin and revoked its temporary session. Clean-profile Helium
loaded the pairing page at that address with normal TLS checks and no
resolver override. This does not test the browser's physical USB chooser.

Release 5 on the physical board: one USB-paired HTTPS test client invited
a second client over Wi-Fi. The latter read the saved settings without
USB. Unauthenticated invitations and reuse of the redeemed code were
rejected. Both test sessions were revoked and access denied afterwards.
Helium loaded the new pairing page by IP. The full browser interaction
was tested against a simulated HTTPS device, not a physical phone.
