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
nix flake check "$ref"
nix develop "$ref" --command bash build.sh test
```

The default package is the simulator. The shell provides pkg-config,
SDL2, JSON, Mbed TLS, eSpeak NG and libsamplerate for development in the
original checkout. Check targets: simulator compilation, core, and voice
(including text recovery, voice contract and HF1). No speech weights or
external services are needed.

For disconnected work use only verified local inputs. With the locked
nixpkgs source already present, evaluate without building:

```bash
nix --offline flake check --no-build --all-systems --no-update-lock-file \
  --option allow-import-from-derivation false "$ref"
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
