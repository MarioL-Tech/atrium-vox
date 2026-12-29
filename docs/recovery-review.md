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

The host test compares the existing remote `/settings` handler with and
without a **test-only veto in its preferences callback**. Each row starts
a fresh process with A running and selected, B absent and nothing staged.
The marker stands in for storage and always refuses without writing.

| Initial A state | Baseline marker calls | Candidate marker calls |
| --- | ---: | ---: |
| Pending, read succeeds | 0 | 0 |
| Same pending state, read fails | 1 | 0 |
| VALID, read succeeds | 1 | 1 |

A readable pending trial requests the reset timer and returns 409 before
reading the form. A failed initial read does neither. The candidate then
blocks the proposed preferences even if the state becomes readable again.
Authorized reads remain available. Both the veto and the failing marker
produce 500 in this fixture; the response alone cannot identify the cause
or establish that a real write was prevented. Do not resend.

This is not firmware policy. It neither validates every readable state
nor changes reset, updates or access revocation. USB was not exercised.
By source, temporary Studio shares the preferences handler, but Wi-Fi
setup can revoke LAN access before joining and separately save the network
profile. Disable LAN has its own revocation path. The test does not guard
those operations or change their eligibility.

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
layout, rollback, review-only compile selection and current embedded
Studio assets. The release allowlist is unchanged. The verifier receives
one invalid byte, not a key. Even though the ordinary Studio and update
handler are linked, **no update can authenticate**.

One disposable ESP-IDF 5.5.7 link with the committed Studio assets produced
an 880,624-byte application. The executable sections matched the application
segments (754,250 bytes); application and bootloader rollback were enabled.
The build was discarded, not installed. This is link evidence only.

## Still unproven

The host substitutes do not run the bootloader, radio, TLS, browser
authentication, persistence, real flash or rollback. The fixture is not a
readback API. Neither the link nor the host checks demonstrate restart into
A, authenticated administration on a particular board, or the ability to
repair B. Those require independent qualification, including a real
authorized maintenance path with B unusable. See [OTA](ota.md) for the
consequences of overwriting the inactive application. A failed trial can
still return to R6; a missing reply is not permission to resend.
