# Signed firmware updates (experimental)

**Keep the affected R6 display assembly off.** The [display hold](#optional-seven-pin-display)
overrides all routine instructions below, including advice to maintain power.

**The tester confirmed a wireless update from release 1 to release 2 on
an ESP32-C3 SuperMini. Rollback remains unverified on hardware.**
The existing `lan` image and bootloader cannot install this feature over Wi-Fi.
Do not install an application-only image over the old bootloader. The initial
USB installation must include the matching rollback-enabled bootloader,
partition table, initial OTA metadata and baseline application. Preserve NVS.
Back up any important settings first and have a USB recovery plan. Do not
change a bootloader over an unreliable power connection.

## What changes

Only the `ota` and `ota-display` variants expose GET and POST `/firmware` through the authenticated
[HTTPS editor](lan.md), not the temporary setup AP. USB enrollment, certificate
verification and browser pairing are required. Browser authorization is
separate from release signing. Releases 1–2 used owner keys instead.

Release 3 was installed over USB in the inactive slot. The 866,336-byte
application passed image and flash verification. After Wi-Fi reconnected,
USB pairing invitations worked and readback confirmed sequence 3 valid in
slot A and sequence 2 valid in slot B. This was not a rollback test.

Release 4 was installed from release 3 over the authenticated HTTPS endpoint
using a USB-paired client. The board accepted the 867,152-byte signed package
(867,024-byte application), rebooted into slot B and reported trial true,
then false. The saved Studio settings matched before and after the update.
The bootloader and partition table were not reflashed.

Release 5: the board accepted a 870,256-byte signed upload from release 4,
booted the 870,128-byte application in slot A and cleared trial status.
The authenticated settings response matched before and after the reboot.
See [wireless pairing checks](lan.md) for the new invitation flow.

### Keep USB changes separate from wireless updates

Finish routine USB changes before **Install and restart**. From upload
until the outcome is known and any restart and trial are complete, avoid
USB Wi-Fi setup, temporary USB Studio, LAN disable or replacement, and
manual resets. **A missing reply means the outcome is unknown. Do not resend.**

On R6 and in the current source, USB changes do not cancel an upload.
Stopping HTTPS can wait while the upload selects the next boot image.
The USB change can then take effect before restart. Temporary Studio can
delay restart; Wi-Fi setup or LAN disable can remove the HTTPS identity
needed for trial confirmation. Rollback does not restore shared Wi-Fi
or LAN settings. Urgent access revocation is a separate safety decision.

### Reading Studio update status

The [display hold](#optional-seven-pin-display) still applies. This is
not an instruction to power or connect the device.

**The editor loaded in each tab determines its safeguards.** A firmware
change does not replace an open page. The tab that sent the upload pauses
polling, though a pending reply can still change its status. **Preserve
any visible upload result there before leaving or reloading.** If the
result was lost or hidden before you saw it, the outcome is unknown.
Do not resend, even if an older editor says “Reload to retry.”

Another release 6 tab can show **Live** with a new release and slot while
keeping old settings, the old **Firmware** heading and an enabled Install
button. It has no receipt for the other tab’s upload. After a possible
firmware change, **do not Save or Install from any old tab**.

Only when separately safe, load Studio normally at the verified address
for read-only checks. A stable device should serve its own page and script,
but the two requests can span a restart. “Reload in 20 seconds to confirm”
is misleading. A reload cannot prove both files came from the same boot,
recover a missing receipt or prove the running image is VALID.
Even a familiar layout can run a different script. Do not use a page for
actions if the files might not match.

**The checks and warnings below describe the development editor, not
release 6.**
Even an unsuccessful upload can erase the previous fallback. Review recovery
options before confirming **Install and restart**. The progress bar tracks
browser upload, not validation.

On OTA builds, package selection waits for a non-trial firmware report
and matching running release in diagnostics. A 401 still locks Studio.
If no usable diagnostics report has arrived yet, a later successful poll
can supply the first match.

**When Studio detects a hidden page before upload**, it pauses polling
and discards the package preview. On return, wait for fresh firmware and
diagnostics checks. A file still in the picker is only a selection.
Check the file, select **Review package** and read the new release and
size before choosing **Install and restart** and confirming separately.
If the picker itself hides Studio, you can review the file it returns
without opening the picker again. Hiding Studio does not cancel an
upload already sent. Check its separate result under Firmware.

Only checks started while visible after the latest return can enable
review. Earlier replies can still block it. If firmware information is
unavailable, reload Studio to start over. Neither a visibility change
nor a skipped poll proves a reboot. These checks depend on the browser
reporting the page as hidden. Native picker and prompt behavior has not
been verified.

After a usable diagnostics report, a failed poll before upload clears the
package choice and disables selection and Install for this page, even if
the first firmware report is still pending. **Reload Studio and review
again** before choosing a package. A return to **Live** does not restore
the review. This interruption is not evidence of a reboot and does not
change Save or trial restrictions. A poll still in flight does not by
itself trigger this package block.

If Studio observes conflicting releases, a changed running slot or
decreasing uptime, it discards the selection, hides the outdated trial
and device status, and disables Install and preference Save for this
page. Even a return to the original values
does not restore them. **Reload Studio and review again.** If an upload
was already issued, read its result under Firmware first. A status change
does not cancel an upload or recall a preference save.

**Settings conflict** means the OTA page received HTTP 409 on a settings
save. This also ends the review immediately, even before the initial
firmware report. It does not identify a trial, a staged update or a storage
failure. A lost Save response is different: the save is unconfirmed and
Save stays disabled, but loss alone does not discard a package selection.
Install can start while Save is pending. If it did, check the separate
upload status under Firmware before reloading.

These are browser checks on separate observations, not proof of the current
boot. Polls can miss a reboot (same release and slot, uptime already caught
up), a rollback between samples, or a change after the last poll. Diagnostics
do not include trial state. This adds no server-side precondition binding an
upload to the reviewed release or slot and makes no rollback guarantee.

The development editor compares the complete response body as ASCII bytes,
not decoded text. A byte-order mark, another encoding such as UTF-16, or
even a trailing newline makes the upload outcome **unknown**. Do not resend.

- **Not staged** requires HTTP 400 with exactly `Update rejected.`. This can
  mean rejection before writing, interruption or a failed final digest. It
  does not say whether the previous fallback survived.
- **Outcome unknown** includes a lost reply or an unexpected response body.
  Do not resend. Check the running release, slot and trial status, and
  reassess recovery. A 401 still locks Studio.
- **Staged** requires HTTP 200 with exactly `Staged`. Boot selection is not
  proof of a restart, a completed trial or a working display. During an
  approved update keep power connected through restart. Reload Studio and
  check the running release, slot and trial status. Reloading only reads
  status. The absence of a trial notice does not prove the running partition
  is valid: the app also reports `trial=false` if it cannot read the state.

The device verifies a signed manifest before erasing the inactive application
slot. It checks project, C3 chip ID, signed release number and size, streams
the image with a 2 KiB buffer, compares SHA-256, then calls ESP-IDF image
validation and selects the new partition. No OTA code writes the profile or
LAN identity. The editor prevents settings writes during trial. Future firmware
must keep NVS backward compatible until confirmation. A failed transfer can
erase the inactive slot, not the running app.

On a pending-verification boot a 90-second timer requests a reset if the
trial is still pending when its callback runs. It is not a hard cutoff for
confirmation and cannot recover all hardware hangs. An unconfirmed reset
is intended to trigger ESP-IDF rollback. A reset after confirmation is not
an automatic rollback.

**The stricter continuity check is for future builds, not installed
release 6.** R6 samples the connection and can miss a loss between polls.
The new check starts after server startup, with an observed station IP
and a running HTTPS server handle. It requires 15 full seconds on the
microsecond clock. A delivered station disconnect or stop restarts the
interval even if the IP returns between polls. Missing readiness, an invalid
or regressing clock, or a failed final check also requires a fresh interval.
The application rechecks the handle and makes its decision at the final
station event snapshot. A later loss cannot recall that decision.

This checks callbacks and local state, not uninterrupted radio connectivity,
a responding HTTPS endpoint or a successful browser login. The interval
can restart without extending the reset timer. **After an update from
release 6, an unconfirmed trial may revert to the R6 display build.**

### Optional seven-pin display

**Hold:** R6 passed firmware health but the panel developed vertical lines.
Keep the affected assembly off. Do not repeat that installation. See the
[offline diagnostic](gc9a01.md); it is not selected by this build.

**Neither signed OTA nor rollback isolates panel power.** The confirmed
display build attempts panel initialization before Wi-Fi and the update
service are available. Rejection during manifest or compatibility checks
leaves the older non-display fallback intact. Staging targets that fallback
slot: an interrupted transfer or failed image check can leave it erased
or incomplete. Until boot selection changes, the display build remains
selected. If a replacement boots but resets before confirmation, rollback
is intended to return to the confirmed display build, not the older
non-display build. This rollback path is unverified on hardware.

Only after verifying [wiring, supply and load](wiring.md), use
`bash build-c3.sh ota-display` **instead of** the `ota` build step below.
Both use the same release directory, signer and partition layout. Never
reuse a release directory across variants. Ordinary `ota` omits the panel.

The display variant attempts one static idle face (two turquoise eyes
and a ring) per boot before radio startup. No backlight pin, microphone
or speaker is used. A detected initialization, transfer or cleanup error
prevents trial confirmation but leaves the network and USB status paths
available. The same 90-second reset timer applies. Even on success the
station and HTTPS service must still pass their full health interval.
The write-only interface cannot detect a missing panel, dark backlight,
incorrect colors or invisible pixels. **A blank screen does not imply
rollback.** Check the release and trial state independently; never retry
an ambiguous upload.

### Eyes review only

The [inert link check](gc9a01.md#inert-c3-integration) does not change
either release variant or installed firmware. **R6 can still drive the
panel if selected again, including on rollback.** Do not install the
review build or use it for recovery.

The review requires local station and server readiness, no pending trial
or staged update, and exclusive access against the uploader. A trial
must pass normal health confirmation. An already VALID restart does
**not** get another 15-second trial interval. After confirmation, a
station disconnect or stop remains latched for the rest of that boot,
even on reconnect. A server-only stop blocks readiness while stopped
but does not set that latch.

The C3 adapter checks the running and selected slot against two distinct
CRC-checked OTA sequences, both explicitly VALID. It brackets measurement
with layout checks, verifies both app images and hashes each measured
length including the appended ESP digest. The synthetic action binds
that review to a fresh boot nonce; the candidate measures again before
display. Matching bytes, including those of the alternate slot, prove
neither independent provenance nor a safe or successful boot. How to
authenticate an independent owner action against audited images remains
undecided. This is not a new attestation or activation API.

An upload cannot reserve during measurement or display, including bus
cleanup. A known pre-render denial leaves one update opportunity, as
does a successful sequence with clean close. Failure once handed to the
renderer seals both paths for this boot. A winning upload reservation
blocks display and any further upload this boot **even on pre-erase
rejection** or lost reply. These restrictions are for inert review
only, not a change to shipping recovery policy.

## Managed local signing (optional Linux workflow)

For a trusted single-user workstation with OpenSSL 3 and user-scoped
`systemd-creds`, the local helper generates a P-256 signer and pipes the
private key between processes without writing a plaintext key file.
Use only a trusted checkout. Processes running as the same user can also
request decryption. Keep the private directory hidden from build sandboxes.

```sh
python3 firmware/esp32c3/local_sign.py init   # only for a new signer
python3 firmware/esp32c3/local_sign.py check
export VOX_PUBLIC_KEY="$PWD/private/ota/verify.pem"
export VOX_RELEASE=2
bash build-c3.sh ota
# Review the build before signing.
python3 firmware/esp32c3/local_sign.py sign "$VOX_RELEASE"
```

The package is written alongside the binary in the release build directory.
The helper reserves the release number for that image and rejects reuse for
different bytes. Initialization refuses to replace an existing signer.
The encrypted credentials in `private/ota/` and `private/recovery/` are
ignored by Git. Check and sign repair one missing credential file from its
verified counterpart, not a corrupted credential or missing directory.
These are **same-machine copies**, not a disaster recovery backup. Never
delete the checkout or run `git clean -fdx` without safeguarding this data.
Losing the machine, OS credential secrets or both copies may require a new
signer and a trusted USB reinstall. No remote backup is performed.

## Separate offline signing host (alternative)

Use dedicated **P-256** release keys. Keep the private key offline, backed up,
outside the checkout and never on the ESP32. No private key is shipped.
The build needs only a public SPKI PEM. The signing host needs OpenSSL 3.
For example, on a trusted signing host, choose two new file paths:

```sh
umask 077
openssl genpkey -algorithm EC -pkeyopt ec_paramgen_curve:P-256 -aes-256-cbc -out release-private.pem
openssl pkey -in release-private.pem -pubout -out release-public.pem
```

With the [LAN build prerequisites](lan.md#validation) including
`VOX_MDNS_DIR`, set a positive decimal release number (up to nine digits).
Use a fresh build directory per release and never sign two different images
with the same number.

```sh
export VOX_PUBLIC_KEY=/path/to/release-public.pem
export VOX_RELEASE=2
bash build-c3.sh ota
```

Use a lower baseline release for initial USB installation (e.g. 1). Review
the release build and transfer its application to the signing host. Sign **only**
a trusted build; metadata and public key checks alone do not authenticate the
origin of a binary.

```sh
python3 firmware/esp32c3/release.py sign release-public.pem release-private.pem \
  build/esp32c3-ota-2/vox_ota.bin release-2.vox
```

The wrapper is 128 bytes: ASCII VOXOTA01, little-endian uint32 image length
and release, SHA-256 of the entire image, one DER signature length byte,
ECDSA/SHA-256 signature over the first 48 bytes and zero padding. The normal
ESP-IDF application follows. The maximum image is 2,031,616 bytes. The browser
never signs anything. A matching public key and newer release are required;
rotation of the pinned signer requires a trusted USB installation.

These are application-level update checks, **not** hardware Secure Boot, flash
encryption or eFuse anti-rollback. They do not prevent physical reflashing or
protect unencrypted NVS. A release must not be trusted solely because it is
downloadable from a public repository.

## Verification

Run `bash build-c3.sh test`, `bash build-c3.sh lan-test` and
`bash build-c3.sh ota-test`. The latter uses disposable test keys, a synthetic
application, OpenSSL, Python 3 and host Mbed TLS 3.6. It tests signing,
validation, stream interruption, failed storage operations and the health
gate. No device or network access. The browser flow was exercised with
simulated HTTPS responses, not a real firmware transfer.

### ESP32-C3 test builds

Releases 1 and 2 built with ESP-IDF 5.5.7, RISC-V GCC 14.4.0 and Espressif
mDNS 1.16.1. Both had the following sizes:

| Resource | Used (bytes) | Remaining (bytes) |
| --- | ---: | ---: |
| Rollback bootloader | 13,152 | 19,616 |
| Application in one OTA slot | 857,936 | 1,173,680 |
| Linker-reported DRAM (not runtime heap) | 110,858 | 210,438 |

Both bootloader configurations enabled rollback. Image checksums, digests,
release descriptors and partition tables passed offline verification. The
signed release 2 package (858,064 bytes) passed the same host updater tests
with simulated flash as the synthetic fixture. Chromium selected the actual
package at phone and desktop widths with mocked server responses.
Disposable signing keys are for tests only: do not deploy those builds.
Use a private, backed-up signer for the first real USB baseline.

### USB baseline result

Release 1 built with the managed signing identity was installed over USB.
The flash tool verified the bootloader, partition table, OTA metadata and
application. The NVS partition was not erased. Two post-reset USB queries
confirmed Wi-Fi connectivity without re-entering credentials and reported
181,912 bytes of free 8-bit heap. This was not an OTA transfer.

### First wireless update

The tester reported success after uploading the signed release 2 package
through HTTPS Studio and checking the release after restart. This exercised
the normal update path, not recovery from a failed boot.

Remaining hardware checks: confirm saved settings, check
heap and stack during TLS and flash writes, interrupt a transfer, and verify
bootloader recovery from an unconfirmed trial on a recoverable test board.
