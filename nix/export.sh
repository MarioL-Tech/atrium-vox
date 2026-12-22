#!/usr/bin/env bash
# Export only the reviewed simulator inputs, before Nix sees the flake.
set -euo pipefail
cd "$(dirname "$0")/.."
[[ ! -L build ]]
regular() {
  [[ -f $1 && ! -L $1 && $(realpath -- "$1") == "$PWD/$1" &&
     $(stat -c %h -- "$1") == 1 ]]
}
regular tests/public.sources
mkdir -p build
dest=$(mktemp -d build/vox-linux.XXXXXXXX)
for path in flake.nix flake.lock nix/sources; do
  regular "$path"
  cp --parents "$path" "$dest"
done
while IFS= read -r path || [[ -n $path ]]; do
  [[ $path == build.sh || $path =~ ^(sim|tests|firmware/(audio|communication|display|src))/[a-zA-Z0-9_-]+\.(cpp|hpp|json)$ ]] || exit 2
  # Never read an unreviewed host input, even if its extension looks right.
  grep -Fqx -- "$path" tests/public.sources || exit 2
  [[ $path != *.json || $path == tests/relay-draft1.json || $path == tests/voice-draft1.json ]] || exit 2
  regular "$path" || exit 2
  cp --parents "$path" "$dest"
done < "$dest/nix/sources"
realpath "$dest"
