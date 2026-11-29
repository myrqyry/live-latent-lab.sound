#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "$1")"
assets="$(realpath "$2")"
device="${3:-cpu}"
[[ "$device" == cpu || "$device" == vulkan ]]
work="$(mktemp -d /tmp/sound-codec-obs.XXXXXX)"
pid=""
cleanup(){ if [[ -n "$pid" ]]; then kill "$pid" 2>/dev/null || true; wait "$pid" 2>/dev/null || true; fi; rm -rf "$work"; }
trap cleanup EXIT
mkdir -m700 "$work/lll-sound-tts"
export XDG_RUNTIME_DIR="$work"
binary="$assets/$device/codec-v0.1.0-bin-linux-x64-$device/bin/tts-server"
python3 "$repo/tools/tts_worker.py" --mode reader --assets "$assets/models" --socket "$work/lll-sound-tts/speech.sock" --device cpu \
 --codec-cpp-server "$binary" --codec-cpp-backbone "$assets/models/Soprano-1.1-80M.Q8_0.gguf" \
 --codec-cpp-model "$assets/models/codec-Q8_0.gguf" --codec-cpp-device "$device" >"$work/reader.log" 2>&1 & pid=$!
for i in $(seq 1 100);do [[ -S "$work/lll-sound-tts/speech.sock" ]]&&break;kill -0 "$pid";sleep .1;done
test -S "$work/lll-sound-tts/speech.sock"
inc="$(pkg-config --variable=includedir libobs)/obs"
"${CXX:-c++}" -std=gnu++17 -O2 -pthread -I"$inc" "$repo/tests/verify-tts-obs.cpp" $(pkg-config --libs libobs) -o "$work/probe"
QT_QPA_PLATFORM=offscreen xvfb-run -a timeout 120 "$work/probe" "$module" "$repo/data" codec_cpp default >"$work/obs.log" 2>&1 || { cat "$work/obs.log" "$work/reader.log";exit 1; }
grep -E 'SOUND_NATIVE_CODEC_CPP controls=1 cancel=1 recovered=1|SOUND_TTS_REAL_OBS backend=codec_cpp.*pass=1' "$work/obs.log"
grep -F "SOUND_CODEC_CPP_READY $device" "$work/reader.log"
