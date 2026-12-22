#!/usr/bin/env bash
# Export only the reviewed simulator inputs, before Nix sees the flake.
set -euo pipefail
cd "$(dirname "$0")/.."
[[ ! -L build ]]
mkdir -p build
dest=$(mktemp -d build/vox-linux.XXXXXXXX)
for path in flake.nix flake.lock nix/sources; do
  [[ -f $path && ! -L $path && ! -L nix ]]
  cp --parents "$path" "$dest"
done
while IFS= read -r path || [[ -n $path ]]; do
  [[ $path == build.sh || $path =~ ^(sim|tests|firmware/(audio|communication|display|src))/[a-zA-Z0-9_-]+\.(cpp|hpp|json)$ ]] || exit 2
  [[ -f $path && ! -L $path && $(realpath -- "$path") == "$PWD/$path" ]] || exit 2
  cp --parents "$path" "$dest"
done < "$dest/nix/sources"
realpath "$dest"
