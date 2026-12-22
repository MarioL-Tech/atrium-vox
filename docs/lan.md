# Local HTTPS Studio (experimental)

**Initial browser access confirmed on ESP32-C3.** Neither the USB
diagnostic nor the regular setup image starts this service. Do not expose a device to the internet,
forward ports or use it on an untrusted network.

## Intended use

1. Configure Wi-Fi using [USB setup](onboarding.md). On a private IPv4 LAN
   with the LAN firmware installed, open the trusted local `web/pair.html`
   in Chromium. For first use select **Local Wi-Fi access → Enable / replace
   LAN identity**. Skip this if already enrolled. Replacing the identity
   changes the certificate and revokes all paired browsers.
2. Select **Pair a browser**. Compare **all 32 bytes** of the USB SHA-256
   fingerprint with the browser's own certificate viewer at **https://vox.local/**.
   This certificate is self-signed. Never trust a fingerprint from the site
   itself. If unavailable, changed unexpectedly or different, stop and use
   temporary USB Studio. Do not disable browser TLS checks.
3. On the verified site enter the single-use code, or on a USB-connected
   desktop choose **Pair with USB** to transfer a fresh code automatically.
   Only grant serial access to trusted pages. A new request replaces the
   previous invitation. Codes expire after two minutes or five failed attempts.
4. Only pair private browsers: each can save preferences and, on OTA builds,
   install signed updates. Reopening Studio signs you in automatically. Use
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

## Boundaries

- No LAN listener until explicit enrollment. The device retains its TLS
  identity and the SHA-256 verifier of a random 128-bit key across boots.
  No shared certificate, service account or compiled-in password. NVS is
  still unencrypted, including the TLS private key and Wi-Fi profile.
- mDNS is discovery, not authentication. One device named `vox.local` per
  subnet; the client must support multicast DNS. Client isolation, VPNs and
  name conflicts can prevent discovery. No IP or insecure HTTP fallback.
- HTTPS port 443 serves a public static login shell and script. Both reads
  and writes of settings require a paired browser and a custom request header.
  Writes also require the exact HTTPS origin. LAN routes check hostname and
  private IPv4 subnet. These checks do not replace TLS identity verification.
- A USB invitation authorizes one HTTPS exchange. The browser receives a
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
