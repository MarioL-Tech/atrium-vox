#!/usr/bin/env bash
# Build-only entry point: never opens a serial port.
set -euo pipefail
cd "$(dirname "$0")"
src="$PWD/firmware/esp32c3"
out="$PWD/build/esp32c3"
mkdir -p "$out"
python3 "$src/check.py"
case "${1:-build}" in
  test)
    "${CXX:-c++}" -std=c++17 -Os -Wall -Wextra -Werror -fno-exceptions -fno-rtti \
      tests/probe.cpp -o "$out/host-probe"
    "$out/host-probe"
    exit ;;
  build) ;;
  *) echo 'Usage: bash build-c3.sh [test|build]' >&2; exit 2 ;;
esac
if ! command -v idf.py >/dev/null || ! command -v riscv32-esp-elf-g++ >/dev/null; then
  echo 'Activate ESP-IDF with the ESP32-C3 toolchain first. No native image built.' >&2
  exit 1
fi
export IDF_TARGET=esp32c3 IDF_COMPONENT_MANAGER=0
idf.py -C "$src" -B "$out" -D "SDKCONFIG=$out/sdkconfig" build size
python3 "$src/check.py" "$out"
