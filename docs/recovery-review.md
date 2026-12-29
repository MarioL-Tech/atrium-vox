# Recovery A: offline management review

**Keep the affected R6 assembly powered off. Never sign, install or flash
this prototype.** It cannot accept an update. It is not a replacement for
R5, a repair path or a way to show eyes.

## What survives an incomplete B?

After a failed transfer the inactive application may be missing even if a
lower VALID record remains. The question here is narrower than rollback:
**if confirmed A is already running**, can a previously provisioned operator
still read its management pages without a valid second application?

Run `bash build-c3.sh recovery-test` with Python 3 and a C++17 compiler.
`SANITIZE=1` adds address and undefined-behavior checks. No SDK, browser,
credentials or device is needed. The fixture compiles selected source
sections from the existing non-display OTA application against inert
substitutes. It tests:

- The boot state check, station loop and actual GET handlers. With an
  assumed station, server identity and authorized browser, A answers
  settings, diagnostics and firmware queries with either an absent B
  record or an older VALID B record and independently assumed incomplete
  bytes. Both sector orders are exercised. Peer refusal, authentication
  failure, missing provisioning, offline station and pending-trial timing
  are separate controls. No display review or two-VALID gate runs.
- A separate **test-only** check of a fictional transition. Scope tokens
  stand for independent board, boot, route and freshness observations.
  Audit tokens stand for exact measured images, not version comparisons.
  The fixture assumes a previously checked B winner with intact A and
  checks the subsequent A winner against a fixed example. Missing history,
  inconsistent identity, selection, records, state or measurement cannot
  support that claim. An unreadable B is not proof of an incomplete B.
  Losing history does not itself block management. Even an active state
  read failure can produce `trial=false` in a successful response.
- Direct calls to the existing partition writer's initial guard, **not**
  signed requests. With running = selected = VALID A and the correct slot
  sizes, the review variant can reach a deliberately failing begin double
  for B. Reversed direction and unconfirmed A are refused. No flash handle
  is issued. This is separate from the GET checks and grants no authority.
- Swapped filenames on synthetic 112-byte prefixes. The ordinary OTA
  compatibility check accepts the ordinary v1 descriptor and refuses the
  review descriptor regardless of the name. This is not package validation.

## Reading the offline report

**GET `trial=false`: No trial reported. Running firmware validity and
recovery are unconfirmed.** The last column comes from the simulated boot
read and a separate selection observation, not from Studio or USB.
Only `running = selected = A, state VALID` records all three observations
in that simulation. A failed read says `state unavailable`; a different
selection says `selection mismatch`. Neither is confirmation. A pending
boot remains labeled `pending verification` even after a later simulated
mark. No result establishes image identity, independent readback or repair.

## Settings after a failed boot read

Only `recovery-review` remembers whether the original OTA state read
succeeded. If it failed, the application refuses valid **LAN and temporary
Studio preferences** after parsing and before calling `savePreferences`.
It does not retry the read, even if the state becomes readable. A successful
read is not proof of VALID and grants no additional access.

The host test runs the same extracted handlers with the review flag off
and on. Each request starts a fresh process with A running and selected,
B absent and no real storage. The persistence marker always returns failure.

| Initial A state and request | Ordinary marker calls | Review marker calls |
| --- | ---: | ---: |
| Pending, read succeeds (LAN) | 0 | 0 |
| Same pending state, read fails (each Studio mode) | 1 | 0 |
| VALID, read succeeds (each Studio mode) | 1 | 1 |

A readable pending trial requests the reset timer. Pending and staged LAN
requests still get 409 before the form is read. A failed state read alone
does not arm that timer or set the trial flag. The guard does not block
authorized reads. It returns a handler error **without an application
reply**; the failing storage double yields 500. Neither a missing reply nor
a generic 500 confirms refusal to an operator. Do not resend.

This is not a shipping fix or a general write lock. The temporary Studio
test calls the local HTTP handler, not USB or a real portal. The separate
Setup `/join` control still accepts a fictional form into RAM; no connection
or profile write is attempted. By source, Setup can revoke LAN access before
joining and separately save the network profile. Disable LAN and browser
withdrawal have separate paths. None is gated by this preference check.

## Matching the Studio page and script

Recovery A reads only the frozen `studio.html` and `studio.js` in
`firmware/esp32c3/main/recovery_studio/`. The generator checks the exact
pair and names the script from both inputs. The page, LAN and temporary
Studio use that one path, with no `/studio.js` alias. Missing or changed
inputs or a stale generated header stop the review build.

Ordinary Studio still uses the files directly in `main/` and the
`/studio.js` path. Its fixes do not reach A automatically. Review any
change to the frozen pair separately. Setup stays separate.

`python3 tests/recovery.py --assets-only` checks both route tables and
the returned bytes with inert host doubles. Changing only the ordinary
HTML or only its script must leave A's generated header and responses
unchanged. Each editor requests a script path absent from the other.
This does not predict an HTTP error code, test a browser or disable an
already open tab. See [Studio update status](ota.md#reading-studio-update-status).
Both historical links below predate this change.

## Disposable C3 link

`bash build-c3.sh recovery-review` is a build-only check for an existing
offline ESP-IDF environment with the mDNS component. It shares the LAN,
OTA, trial and rollback code. It selects neither display mode and has no
activation path. No application display commands at boot does **not** mean
a powered panel resets, goes dark or loses backlight power.

The review uses fictional version 1, a separate
`build/esp32c3-recovery-review` cache and the IDF project and application
name `vox_recovery_review` (`vox_recovery_review.bin`). The output check
requires that mapping and embedded descriptor, the normal partition
layout, rollback, review-only compile selection and frozen Studio
assets. The release allowlist is unchanged. The verifier receives
one invalid byte, not a key. Even with the update handler present,
**no update can authenticate**.

Before the preference guard, one disposable ESP-IDF 5.5.7 link produced
an 880,624-byte application. The executable sections matched the application
segments (754,250 bytes); application and bootloader rollback were enabled.

At `30bfae29`, one ESP-IDF 5.5.7 link with the guard and committed Studio
assets produced an 880,672-byte application. All 754,302 executable bytes
matched the application segments. The partition table was unchanged and
rollback remained enabled in both the application and bootloader.

The linked boot code stores whether the initial state query succeeded,
not whether the image is VALID. LAN and temporary Studio register the
same POST handler. After parsing preferences, both paths test that stored
byte. Zero branches to an error return before the preferences storage
call. This is disassembly evidence; only the host doubles exercised the
outcomes above. Both builds were discarded, not installed.

## If Studio is unavailable after startup

- **401 from the trusted device:** the service answered but refused that
  request. A failed page load or “Studio locked” alone proves neither
  refusal nor lost pairing.
- **Wi-Fi online:** not proof that Studio started. In a separate simulation
  (`c227c6bd`), a failed start left no handler. A brief disconnect between
  polls did not trigger another start. The loop had to see Wi-Fi offline
  and then online. The 30-second check only attempts Wi-Fi reconnection
  when offline; it does not restart Studio.
- **Do not force a disconnect or resend.** Startup can fail before HTTPS
  starts or after a POST handler was registered and then removed. A
  stopped service does not rule out an earlier write.

## Still unproven

The host doubles do not run the bootloader, radio, TLS, browser
authentication, storage or rollback. Cold-start continuity requires an
independently verified cold boot of confirmed A with B unusable and a
fresh protected read on that boot from the previously paired browser at
the same trusted origin. New pairing establishes new access, not continuity.
Repair still needs separate qualification with B unusable. See [OTA](ota.md):
a failed trial can still return to R6.
