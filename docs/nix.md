# Linux simulator

NixOS first; the [C++17 and SDL2 build](setup.md) remains independent of
Nix. Firmware still uses ESP-IDF. No service, module, device permissions,
account, model, radio or firmware update is configured by the flake.

## Keep the checkout out of the store

Nix snapshots a flake **before** its source filters run. Do not pass your
whole working directory, including via Git if it tracks CAD. From the
repository root, review [the manifest](../nix/sources) and its contents
first, then export a fresh snapshot after each edit:

```bash
src=$(bash nix/export.sh) || exit 1
ref="path:$src"
```

Only flake metadata, the manifest and named regular host sources are
copied. Host inputs must also be on the [public text list](distribution.md);
only the two named protocol fixtures are allowed as JSON. No ESP-IDF
tree, hardware, models, board records, private files
or generated builds belong in the snapshot. The store is public locally.
Use a trusted checkout, not a tree being modified concurrently.

## Targets

For a normal build with permission to obtain dependencies:

```bash
nix build "$ref#simulator"
./result/bin/vox
nix run "$ref#virtual"
nix flake check "$ref"
nix develop "$ref" --command bash build.sh test
```

The default package is still the original simulator. The separate
`virtual` target builds [Virtual Vox](virtual.md), runs the synthetic
controller and dummy-display checks, and installs only `bin/virtual-vox`.
It starts idle. The interactive desktop still needs a working display;
neither the build nor the app needs a microphone or speaker.

The shell provides pkg-config,
SDL2, JSON, Mbed TLS, eSpeak NG and libsamplerate for development in the
original checkout. Check targets: simulator compilation, core, and voice
(including text recovery, voice contract and HF1). No speech weights or
external services are needed.

The separate `nix develop "$ref#talk"` shell adds SDL2_ttf,
whisper.cpp, fontconfig and Python for the owner-operated
[conversation app](talk.md). Run its build and launcher in the original
Vox checkout, not the temporary export. The shell includes no model,
Relay checkout, account or automatic device access.

For disconnected work use only verified local inputs. With the locked
nixpkgs source already present, evaluate without building:

```bash
nix --offline flake check --no-build --all-systems --no-update-lock-file \
  --option allow-import-from-derivation false --option substitute false \
  --option builders "" --option max-jobs 0 "$ref"
```

`--offline` alone does not prevent fixed-output downloads. Never test
availability with Nix filesystem builtins on derivation outputs. Verify
literal output paths from the shell and inspect the complete dry-run plan
before any build. Stop if dependencies are missing.

## Validation

At pin 9412c284, both Linux systems evaluated. The x86_64-linux core
check actually built and passed in Nix. The pinned SDL2 and JSON closures
were not fully cached; simulator and voice checks passed with local host
tools from the exported tree, **not** as Nix builds. The developer shell
and aarch64-linux are evaluation-only. Synthetic extra files were excluded,
a symlink in place of a listed input was refused, and restoring a regular
file allowed a fresh export.

The Virtual Vox package and check also evaluated on both architectures.
With cached x86_64 host tools, the allowlisted export built and passed
controller and dummy-display checks. A copy of the binary launched from
an empty working directory on a private 800×480 desktop and completed
a guided pair and a silence example. That is not a pinned Nix build or
a claim that the executable runs without its shared libraries.
