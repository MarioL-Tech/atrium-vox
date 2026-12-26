#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")"
mkdir -p build
compile=("${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -pedantic -O2)
case "${1:-all}" in
  all|test|sim|voice|studio|relay|voice-contract|onboarding|wake-probe|conversation|pipeline|dual-speech|virtual|virtual-trial|talk|talk-check|handoff) ;;
  *) echo 'Usage: bash build.sh [all|test|sim|voice|studio|relay|voice-contract|onboarding|wake-probe|conversation|pipeline|dual-speech|virtual|virtual-trial|talk|talk-check|handoff]' >&2; exit 2 ;;
esac
if [[ ${1:-all} == handoff ]]; then
  "${compile[@]}" tests/handoff.cpp -o build/vox-handoff
  ./build/vox-handoff --check
  exit
fi
if [[ ${1:-all} == talk || ${1:-all} == talk-check ]]; then
  modules=(whisper espeak-ng samplerate nlohmann_json sdl2 SDL2_ttf)
  pkg-config --exists "${modules[@]}" || { echo "Check development packages: ${modules[*]}" >&2; exit 2; }
  flags=$(pkg-config --cflags --libs "${modules[@]}")
  libdir=$(pkg-config --variable=libdir whisper)
  compile+=(-pthread -DVOX_GGML_LIBDIR="\"$libdir\"")
  if [[ $1 == talk-check ]]; then
    "${compile[@]}" tests/local_voice.cpp $flags -o build/local-voice
    "${compile[@]}" -DVOX_TALK_CHECK sim/talk.cpp $flags -o build/vox-talk-check
    echo 'Synthetic only: bash tests/talk.sh'
  else
    "${compile[@]}" sim/talk.cpp $flags -o build/vox-talk
    echo 'Desktop built. Check setup without audio: bash talk.sh --check-conversation (docs/talk.md)'
  fi
  exit
fi
if [[ ${1:-all} == virtual || ${1:-all} == virtual-trial ]]; then
  command -v "${compile[0]}" >/dev/null 2>&1 ||
    { echo 'Virtual Vox needs a C++17 compiler. Check CXX or c++ on PATH.' >&2; exit 2; }
  command -v pkg-config >/dev/null 2>&1 ||
    { echo 'Virtual Vox needs pkg-config on PATH.' >&2; exit 2; }
  missing=()
  for module in 'sdl2 >= 2.0.12' espeak-ng samplerate nlohmann_json mbedcrypto; do
    pkg-config --exists "$module" 2>/dev/null || missing+=("$module")
  done
  if (( ${#missing[@]} )); then
    printf 'Missing or incompatible development module: %s\n' "${missing[@]}" >&2
    echo 'Check the Linux dependencies and pkg-config search path in docs/virtual.md.' >&2
    exit 2
  fi
  flags=$(pkg-config --cflags --libs espeak-ng samplerate nlohmann_json mbedcrypto)
  video=$(pkg-config --cflags --libs sdl2)
  if [[ $1 == virtual-trial ]]; then
    "${compile[@]}" -DVOX_RELAY_TRIAL sim/virtual.cpp $flags $video -o build/virtual-trial
    echo 'Ready: bash tests/relay-trial.sh /absolute/path/to/atrium-relay'
    exit
  fi
  "${compile[@]}" tests/virtual.cpp $flags -o build/virtual-test
  ./build/virtual-test
  "${compile[@]}" tests/virtual-display.cpp $flags $video -o build/virtual-display
  "${compile[@]}" sim/virtual.cpp $flags $video -o build/virtual-vox
  echo 'Ready: ./build/virtual-vox (offline demo) or ./build/virtual-vox --help'
  exit
fi
if [[ ${1:-all} == pipeline || ${1:-all} == dual-speech ]]; then
  if [[ $1 == dual-speech && ${2:-} == --signal-only ]]; then
    VOX_WHISPER_MODEL=--signal-only
  elif [[ ! -f ${VOX_WHISPER_MODEL:-} ]]; then
    echo 'Set VOX_WHISPER_MODEL to a trusted local multilingual whisper.cpp model file.' >&2
    exit 2
  fi
  ulimit -c 0
  libdir=$(pkg-config --variable=libdir whisper)
  if [[ $1 == dual-speech ]]; then
    flags=$(pkg-config --cflags --libs whisper espeak-ng samplerate)
    "${compile[@]}" -DVOX_GGML_LIBDIR="\"$libdir\"" tests/dual_speech.cpp $flags -o build/dual-speech
    ./build/dual-speech "$VOX_WHISPER_MODEL"
    exit
  fi
  flags=$(pkg-config --cflags --libs whisper espeak-ng samplerate nlohmann_json mbedcrypto)
  "${compile[@]}" -DVOX_GGML_LIBDIR="\"$libdir\"" tests/pipeline.cpp $flags -o build/pipeline
  ./build/pipeline "$VOX_WHISPER_MODEL" "${@:2}"
  exit
fi
if [[ ${1:-all} == conversation ]]; then
  flags=$(pkg-config --cflags --libs espeak-ng samplerate)
  "${compile[@]}" -DVOX_SYNTHETIC_SPEECH tests/conversation.cpp $flags -o build/conversation-speech
  ./build/conversation-speech
  exit
fi
if [[ ${1:-all} == wake-probe ]]; then
  flags=$(pkg-config --cflags --libs espeak-ng samplerate)
  "${compile[@]}" tests/wake_probe.cpp $flags -o build/wake-probe
  ./build/wake-probe 2
  ./build/wake-probe 6
  exit
fi
if [[ ${1:-all} == onboarding ]]; then
  qr_include=$(pkg-config --variable=includedir zxing)
  flags=$(pkg-config --cflags --libs mbedx509 mbedcrypto)
  qr_libs=$(pkg-config --libs zxing)
  sdl=$(pkg-config --cflags --libs sdl2)
  "${compile[@]}" -isystem "$qr_include" tests/onboarding.cpp $flags $qr_libs -o build/onboarding-test
  ./build/onboarding-test
  "${compile[@]}" -isystem "$qr_include" sim/onboarding.cpp $flags $qr_libs $sdl -o build/onboarding
  exit
fi
if [[ ${1:-all} == voice-contract ]]; then
  flags=$(pkg-config --cflags --libs nlohmann_json mbedcrypto)
  "${compile[@]}" tests/raw_frames.cpp $flags -o build/raw-frames
  ./build/raw-frames
  "${compile[@]}" tests/voice_contract.cpp $flags -o build/voice-contract
  ./build/voice-contract
  "${compile[@]}" tests/hf1.cpp $flags -o build/hf1
  ./build/hf1
  exit
fi
if [[ ${1:-all} == relay ]]; then
  flags=$(pkg-config --cflags nlohmann_json)
  "${compile[@]}" tests/relay.cpp $flags -o build/relay-test
  ./build/relay-test
  exit
fi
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
  "${compile[@]}" tests/playback16.cpp -o build/playback16
  ./build/playback16
  "${compile[@]}" tests/capture16.cpp -o build/capture16
  ./build/capture16
  "${compile[@]}" tests/aperture.cpp -o build/aperture
  ./build/aperture
  "${compile[@]}" tests/activity16.cpp -o build/activity16
  ./build/activity16
  "${compile[@]}" tests/conversation.cpp -o build/conversation
  ./build/conversation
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
