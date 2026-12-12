#!/usr/bin/env bash
# Actual CUDA speech via the existing private reader and built libobs module.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
: "${SOUND_MOSHI_WORKER:?Set qualified native worker}"
: "${SOUND_MOSHI_RUNTIME:?Set pinned Moshi release directory}"
: "${SOUND_MOSHI_MODELS:?Set pinned model directory}"
module=$(realpath "${1:?Pass built TTS-enabled Sound module}")
data=$(realpath "${2:-$root/data}")
work=$(mktemp -d /tmp/sound-moshi-obs.XXXXXX)
echo "Evidence: $work"
pid=
cleanup(){ if [[ -n "$pid" ]];then kill "$pid" 2>/dev/null||true;wait "$pid" 2>/dev/null||true;fi; }
trap cleanup EXIT
# Preserve actual GPU admission domain even though OBS uses isolated runtime.
export LLL_GPU_INIT_LOCK_DIR="${LLL_GPU_INIT_LOCK_DIR:-${XDG_RUNTIME_DIR:-/run/user/$(id -u)}}"
export XDG_RUNTIME_DIR="$work"
if [[ -n "${SOUND_MOSHI_READER_PYTHON_ROOT:-}" ]];then
    # Test actual managed launcher with an existing qualified interpreter;
    # only tiny scripts are copied, model/runtime assets remain on storage.
    mkdir -p "$work/data" "$work/assets"
    cp -a "$data/." "$work/data/"
    reader="$work/data/reader-runtime"
    mkdir -p "$reader/worker" "$reader/moshi-native"
    cp "$root/tools/reader-runtime/run-reader" "$reader/run-reader"
    cp "$root/tools/"{tts_worker,native_zonos3,native_codec_cpp,native_moshi}.py "$reader/worker/"
    ln -s "$(realpath "$SOUND_MOSHI_READER_PYTHON_ROOT")" "$reader/python"
    ln -s "$(realpath "$SOUND_MOSHI_WORKER")" "$reader/moshi-native/moshi-resident"
    # The worker uses $ORIGIN; retain the adjacent patched library.
    ln -s "$(realpath "$(dirname "$SOUND_MOSHI_WORKER")/libmoshi-loam.so")" "$reader/moshi-native/libmoshi-loam.so"
    ln -s "$(realpath "$SOUND_MOSHI_RUNTIME")" "$reader/moshi-native/runtime"
    ln -s "$(realpath "$SOUND_MOSHI_MODELS")" "$work/assets/moshi"
    c++ -std=gnu++17 -O2 -pthread -I"$(pkg-config --variable=includedir libobs)/obs" "$root/tests/verify-tts-obs.cpp" $(pkg-config --libs libobs) -o "$work/probe"
    SOUND_TEST_MANAGED_READER_ASSETS="$work/assets" LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 120 "$work/probe" "$module" "$work/data" moshi_native default >"$work/obs.log" 2>&1 || { tail -65 "$work/obs.log";exit 1; }
    grep -F 'SOUND_MANAGED_READER_SHARED' "$work/obs.log" | grep -F 'pass=1'
    grep -F 'SOUND_MANAGED_READER_REAPED pass=1' "$work/obs.log"
    grep -F 'SOUND_MOSHI_OBS second=1 cancel=1 recovered=1' "$work/obs.log"
    grep -F 'SOUND_TTS_REAL_OBS backend=moshi_native' "$work/obs.log" | grep -F 'pass=1'
    exit 0
fi
mkdir -m700 "$work/lll-sound-tts"
python3 -B "$root/tools/tts_worker.py" --mode reader --device cpu --assets "$SOUND_MOSHI_MODELS" --socket "$work/lll-sound-tts/speech.sock" --moshi-worker "$SOUND_MOSHI_WORKER" --moshi-runtime "$SOUND_MOSHI_RUNTIME" --moshi-model-root "$SOUND_MOSHI_MODELS" >"$work/reader.log" 2>&1 & pid=$!
for i in $(seq 1 100);do [[ -S "$work/lll-sound-tts/speech.sock" ]]&&break;kill -0 "$pid";sleep .1;done
test -S "$work/lll-sound-tts/speech.sock"
c++ -std=gnu++17 -O2 -pthread -I"$(pkg-config --variable=includedir libobs)/obs" "$root/tests/verify-tts-obs.cpp" $(pkg-config --libs libobs) -o "$work/probe"
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 100 "$work/probe" "$module" "$data" moshi_native default >"$work/obs.log" 2>&1 || { tail -45 "$work/obs.log";cat "$work/reader.log";exit 1; }
grep -F 'SOUND_MOSHI_OBS second=1 cancel=1 recovered=1' "$work/obs.log"
grep -F 'SOUND_TTS_REAL_OBS backend=moshi_native' "$work/obs.log" | grep -F 'pass=1'
grep -F 'SOUND_MOSHI_CANCELLED' "$work/reader.log"

if [[ -n "${SOUND_MOSHI_TEST_STREAM:-}" ]];then
    grep -F 'SOUND_MOSHI_STREAM_EARLY' "$work/obs.log"
    grep -F 'SOUND_MOSHI_STREAM_OBS pass=1' "$work/obs.log"
fi
