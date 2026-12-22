# Local HTTPS Studio (experimental)

**Initial browser access confirmed on ESP32-C3.** Neither the USB
diagnostic nor the regular setup image starts this service. Do not expose a device to the internet,
forward ports or use it on an untrusted network.

## Intended use

1. Configure Wi-Fi using [USB setup](onboarding.md). On a private IPv4 LAN
   with the LAN firmware installed, open the trusted local `web/pair.html`
   in Chromium. Select **Local Wi-Fi access → Enable / replace LAN key**.
   USB is the owner channel. Never grant untrusted sites serial access.
2. Keep the 32-character random owner key in a password manager and record
   the public SHA-256 certificate fingerprint separately. The pairing page
   hides both after two minutes. Replacing a key also replaces the certificate.
3. On the same subnet, enter **https://vox.local/**, not HTTP. The certificate
   is device-generated and self-signed, not publicly trusted. Before granting
   a browser exception or entering the owner key, compare **all 32 bytes** of
   the certificate's SHA-256 fingerprint in the browser's own certificate
   viewer with the trusted USB result. Never trust a fingerprint shown by the
   site itself. If unavailable, changed or different, stop and use the
   temporary USB Studio network. Do not disable browser TLS checks.
4. Unlock to read and save preferences. The LAN editor does not accept Wi-Fi
   credentials. Saving keeps Wi-Fi connected. Lock after use. The page also
   locks after ten minutes; this does not expire the underlying owner key.
5. **Disable LAN** over USB to stop HTTPS and mDNS and revoke the key. Starting
   Wi-Fi setup with the LAN firmware also revokes LAN access, even if the
   setup times out. Disable access before moving networks or changing firmware.

## Boundaries

- No LAN listener until explicit enrollment. The device retains its TLS
  identity and the SHA-256 verifier of a random 128-bit key across boots.
  No shared certificate, service account or compiled-in password. NVS is
  still unencrypted, including the TLS private key and Wi-Fi profile.
- mDNS is discovery, not authentication. One device named `vox.local` per
  subnet; the client must support multicast DNS. Client isolation, VPNs and
  name conflicts can prevent discovery. No IP or insecure HTTP fallback.
- HTTPS port 443 serves a public static login shell and script. Both reads
  and writes of settings require a bearer key. The editor sends it in a
  header, not a URL, cookie or browser storage. Settings writes require the
  same HTTPS origin. LAN routes check the hostname and local private IPv4
  subnet. These checks do not replace TLS identity verification.
- No LAN pairing, microphone, agents or remote shell. The regular LAN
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

The application including all three embedded web assets used 846,256 bytes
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
