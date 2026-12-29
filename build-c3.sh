#!/usr/bin/env bash
# Build-only entry point: never opens a serial port.
set -euo pipefail
cd "$(dirname "$0")"
src="$PWD/firmware/esp32c3"
out="$PWD/build/esp32c3"
export VOX_ONBOARD=0 VOX_LAN=0 VOX_OTA=0 VOX_DISPLAY_FIRST=0 VOX_EYES_REVIEW=0 VOX_RECOVERY_REVIEW=0
mode=${1:-build}
if [[ $mode == recovery-review ]]; then
  # Management-only link. No release configuration or signing input.
  export VOX_RECOVERY_REVIEW=1 VOX_RELEASE=1
  mode=ota
elif [[ $mode == eyes-review ]]; then
  # Review-only link. Never enter a managed release directory.
  export VOX_EYES_REVIEW=1 VOX_RELEASE=1
  mode=ota
elif [[ $mode == ota-display ]]; then
  export VOX_DISPLAY_FIRST=1
  mode=ota
fi
defaults="$src/sdkconfig.defaults"
if [[ $mode == setup || $mode == lan || $mode == ota ]]; then
  export VOX_ONBOARD=1
  defaults="$src/sdkconfig.setup"
  out="$PWD/build/esp32c3-setup"
  if [[ $mode == lan || $mode == ota ]]; then
    export VOX_LAN=1
    if [[ ! -f "${VOX_MDNS_DIR:-}/CMakeLists.txt" || ${VOX_MDNS_DIR:-} != /*/mdns ]]; then
      echo 'Set VOX_MDNS_DIR to the absolute path of the Espressif mdns component (directory named mdns).' >&2
      exit 1
    fi
    out="$PWD/build/esp32c3-lan"
    defaults="$src/sdkconfig.setup;$src/sdkconfig.lan"
    if [[ $mode == ota ]]; then
      export VOX_OTA=1
      if [[ $VOX_RECOVERY_REVIEW == 0 && ( ! ${VOX_RELEASE:-} =~ ^[1-9][0-9]{0,8}$ || ! -f ${VOX_PUBLIC_KEY:-} ) ]]; then
        echo 'Set VOX_RELEASE (positive integer) and VOX_PUBLIC_KEY (P-256 public PEM).' >&2
        exit 1
      fi
      out="$PWD/build/esp32c3-ota-$VOX_RELEASE"
      variant=$VOX_DISPLAY_FIRST
      if [[ $VOX_RECOVERY_REVIEW == 1 ]]; then
        out="$PWD/build/esp32c3-recovery-review"
        variant=recovery-review
      elif [[ $VOX_EYES_REVIEW == 1 ]]; then
        out="$PWD/build/esp32c3-eyes-review"
        variant=eyes-review
      fi
      # The managed signer uses one canonical directory per release.
      # Never reuse an IDF cache across variants, or repurpose an old build.
      if [[ ! -e $out ]]; then
        mkdir -p "$PWD/build"
        mkdir "$out"
        printf '%s\n' "$variant" > "$out/display.variant"
      elif [[ -L $out || ! -f $out/display.variant || $(<"$out/display.variant") != "$variant" ]]; then
        echo 'Fresh OTA directory required; refusing a legacy or different display variant.' >&2
        exit 1
      fi
      defaults="$defaults;$src/sdkconfig.ota"
      if [[ $VOX_RECOVERY_REVIEW == 0 ]]; then
        python3 "$src/release.py" configure "$VOX_PUBLIC_KEY" "$VOX_RELEASE" "$out"
      else
        python3 "$src/recovery_assets.py" "$out"
      fi
    fi
  fi
fi
mkdir -p "$out"
python3 "$src/check.py"
case "$mode" in
  recovery-test)
    python3 tests/recovery.py
    exit ;;
  display-test)
    "${CXX:-c++}" -std=c++17 -Os -Wall -Wextra -Werror -fno-exceptions -fno-rtti -pthread \
      tests/display_first.cpp -o "$out/host-display-first"
    "$out/host-display-first"
    "${CXX:-c++}" -std=c++17 -Os -Wall -Wextra -Werror -fno-exceptions -fno-rtti -pthread \
      tests/eyes_review.cpp "$src/main/eyes_owner.cpp" -o "$out/host-eyes-review"
    "$out/host-eyes-review"
    exit ;;
  ota-test)
    "${CXX:-c++}" -std=c++17 -Os -Wall -Wextra -Werror tests/update.cpp \
      $(pkg-config --cflags --libs mbedx509 mbedcrypto) -o "$out/host-update"
    python3 tests/release.py "$out/host-update"
    exit ;;
  lan-test)
    "${CXX:-c++}" -std=c++17 -Os -Wall -Wextra -Werror tests/lan.cpp \
      $(pkg-config --cflags --libs mbedx509 mbedcrypto) -o "$out/host-lan"
    "$out/host-lan"
    exit ;;
  test)
    "${CXX:-c++}" -std=c++17 -Os -Wall -Wextra -Werror -fno-exceptions -fno-rtti \
      tests/probe.cpp -o "$out/host-probe"
    "$out/host-probe"
    "${CXX:-c++}" -std=c++17 -Os -Wall -Wextra -Werror -fno-exceptions -fno-rtti \
      tests/setup.cpp -o "$out/host-setup"
    "$out/host-setup"
    node --check "$src/main/studio.js"
    node tests/pair.cjs
    node tests/firmware.cjs
    exit ;;
  build|setup|lan|ota) ;;
  *) echo 'Usage: bash build-c3.sh [test|display-test|lan-test|ota-test|recovery-test|build|setup|lan|ota|ota-display|eyes-review|recovery-review]' >&2; exit 2 ;;
esac
if ! command -v idf.py >/dev/null || ! command -v riscv32-esp-elf-g++ >/dev/null; then
  echo 'Activate ESP-IDF with the ESP32-C3 toolchain first. No native image built.' >&2
  exit 1
fi
export IDF_TARGET=esp32c3 IDF_COMPONENT_MANAGER=0
idf.py -C "$src" -B "$out" -D "SDKCONFIG=$out/sdkconfig" -D "SDKCONFIG_DEFAULTS=$defaults" build size
if [[ $VOX_RECOVERY_REVIEW == 1 ]]; then mode=recovery-review; fi
python3 "$src/check.py" "$out" "$mode"
