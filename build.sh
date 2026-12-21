#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")"
mkdir -p build
compile=("${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -pedantic -O2)
case "${1:-all}" in
  all|test|sim|voice|studio) ;;
  *) echo 'Usage: bash build.sh [all|test|sim|voice|studio]' >&2; exit 2 ;;
esac
if [[ ${1:-all} == studio ]]; then
  for script in web/*.js; do node --check "$script"; done
  node tests/studio.cjs
  "${compile[@]}" tests/profile.cpp -o build/profile-test
  ./build/profile-test
  exit
fi
if [[ ${1:-all} != sim ]]; then
  "${compile[@]}" tests/check.cpp -o build/check
  ./build/check
fi
if [[ ${1:-all} != test ]]; then
  pkg-config --exists sdl2 || { echo 'Install SDL2 development files and pkg-config' >&2; exit 1; }
  "${compile[@]}" sim/main.cpp $(pkg-config --cflags --libs sdl2) -o build/vox
fi
if [[ ${1:-all} == voice ]]; then
  pkg-config --exists espeak-ng || { echo 'Install eSpeak NG development files' >&2; exit 1; }
  "${compile[@]}" tests/greetings.cpp $(pkg-config --cflags --libs sdl2 espeak-ng) -o build/greetings-voice
  "${compile[@]}" -DVOX_GREETINGS sim/main.cpp $(pkg-config --cflags --libs sdl2 espeak-ng) -o build/vox-voice
  ./build/greetings-voice
fi
