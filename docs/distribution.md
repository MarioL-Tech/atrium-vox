# Source and release boundaries

A public release is not implied by a successful build. Use a trusted,
quiescent working tree. Review changes to the inventory and checker first.
From the repository root, run:

```sh
python3 -B tests/public_source.py
```

[The inventory](../tests/public.sources) lists candidate text inputs, not
an instruction to publish or stage them. The check reads those working
files, including pending additions. It compares tracked names against
working-tree archive exclusions and checks selected indicators without
printing matches. A pass cannot detect every name, network identifier,
secret or personal detail. Review fixtures, translations, generated content
and all outgoing changes separately. Use fictional roles and reserved
addresses for examples. Protocol fixtures are not credentials. Private
network validation and setup tests require synthetic local addresses.

- Keep private configuration, room exports, pairing material, recordings,
  logs and credentials out of the source set. Do not copy a checkout into
  a package or the Nix store. Use the [Linux export](nix.md) only after
  checking its smaller manifest. Never add personal inputs to either list.
- No CAD, third-party renders, screenshots, recordings or demo media are
  included in the text inventory. Recreate previews locally with synthetic
  data. Inspect every frame and its metadata before any separate release.
- The firmware embeds the setup page and the device Studio page and script.
  Review these separately from desktop Studio. A signed update contains
  the application, including its verification key. Signature and image
  checks establish neither privacy nor permission to distribute it.
  Do not publish device-bound builds, flash dumps, generated headers,
  SDK logs, debug files, provisioning output or signer records. Review
  any proposed distributable binary independently for embedded strings,
  build paths, keys, identifiers and provenance.
- Archive attributes are defense in depth. They do not remove tracked
  files from clones, history, existing releases or every hosting service's
  download. Audit history and earlier artifacts separately before sharing.
  Public distribution also needs a license and verified redistribution rights.
