#!/usr/bin/env bash
# Actual isolated libobs + local managed reader. All existing inputs are explicit.
# MODULE DATA STT TTS RELEASE MODELS STT_Q4 TTS_Q4 PYTHON_ROOT WAV EMPTY_WORK_DIR
set -euo pipefail
test "$#" = 11
# Extended cases share the baseline request and transcript counts.
cases=0
for mode in SOUND_TEST_MOSHI_PAIR_STRESS SOUND_TEST_MOSHI_STT_RECYCLE_WAV SOUND_TEST_MOSHI_BARGE; do
    if [[ -n "${!mode:-}" ]]; then cases=$((cases+1)); fi
done
if ((cases>1)); then echo "Select one extended lifecycle case per invocation." >&2; exit 2; fi
root=$(cd "$(dirname "$0")/.." && pwd)
module=$(realpath "$1"); data=$(realpath "$2")
stt=$(realpath "$3"); tts=$(realpath "$4")
release=$(realpath "$5"); models=$(realpath "$6")
stt_q4=$(realpath "$7"); tts_q4=$(realpath "$8")
python=$(realpath "$9"); wav=$(realpath "${10}"); work=$(realpath "${11}")
test -d "$work"
test -z "$(ls -A "$work")"
stage="$work/stage"
mkdir -p "$stage/data/reader-runtime/worker" "$stage/data/reader-runtime/moshi-native" "$stage/assets/moshi"
reader="$stage/data/reader-runtime"
cp "$root/tools/reader-runtime/run-reader" "$reader/run-reader"
cp "$root/tools/"{tts_worker,native_zonos3,native_codec_cpp,native_moshi}.py "$reader/worker/"
ln -s "$python" "$reader/python"
ln -s "$tts" "$reader/moshi-native/moshi-resident"
ln -s "$(dirname "$tts")/libmoshi-loam.so" "$reader/moshi-native/libmoshi-loam.so"
ln -s "$release" "$reader/moshi-native/runtime"
ln -s "$models/Codes4Fun" "$stage/assets/moshi/Codes4Fun"
ln -s "$models/kyutai" "$stage/assets/moshi/kyutai"
ln -s "$tts_q4" "$stage/assets/moshi/tts-q4-transformer.gguf"
for d in "$data"/*; do
    [[ "$(basename "$d")" == reader-runtime ]] || ln -s "$d" "$stage/data/$(basename "$d")"
done
c++ -std=gnu++17 -O2 -pthread -I"$(pkg-config --variable=includedir libobs)/obs" "$root/tests/verify-stt-nemotron-obs.cpp" $(pkg-config --libs libobs) -o "$work/probe"
export SOUND_TEST_MOSHI_WORKER="$stt" SOUND_TEST_MOSHI_PAIR_ASSETS="$stage/assets" SOUND_TEST_MOSHI_STT_Q4="$stt_q4"
export LLL_GPU_INIT_LOCK_DIR="${LLL_GPU_INIT_LOCK_DIR:-${XDG_RUNTIME_DIR:-/run/user/$(id -u)}}"
for rate in ${SOUND_TEST_MOSHI_PAIR_RATES:-48000 44100}; do
    ffmpeg -v error -n -i "$wav" -ar "$rate" -ac 1 -f f32le "$work/fixture-$rate.raw"
    if [[ -n "${SOUND_TEST_MOSHI_STT_RECYCLE_WAV:-}" ]]; then
        ffmpeg -v error -n -i "$SOUND_TEST_MOSHI_STT_RECYCLE_WAV" -ar "$rate" -ac 1 -f f32le "$work/recycle-$rate.raw"
        export SOUND_TEST_MOSHI_STT_RECYCLE_RAW="$work/recycle-$rate.raw"
    fi
    LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout "${SOUND_TEST_MOSHI_PAIR_TIMEOUT:-100}" "$work/probe" "$module" "$stage/data" "$models" "$work/fixture-$rate.raw" "$rate" "$release" >"$work/obs-$rate.log" 2>&1 || { tail -65 "$work/obs-$rate.log";exit 1; }
    grep -E 'SOUND_STT_INITIAL_READY|SOUND_MOSHI_STREAM|SOUND_MOSHI_PAIR' "$work/obs-$rate.log"
    if [[ -n "${SOUND_TEST_MOSHI_STT_RECYCLE_WAV:-}" ]]; then
        grep -F 'SOUND_MOSHI_STT_RECYCLE_RESULT' "$work/obs-$rate.log" | grep -F 'pass=1'
    fi
    if [[ -n "${SOUND_TEST_MOSHI_BARGE:-}" ]]; then
        grep -F 'SOUND_MOSHI_BARGE' "$work/obs-$rate.log" | grep -F 'pass=1'
    fi
    grep -F 'SOUND_MOSHI_PAIR_OBS' "$work/obs-$rate.log" | grep -F 'pass=1'
    grep -F 'SOUND_MOSHI_PAIR_TEARDOWN' "$work/obs-$rate.log" | grep -F 'pass=1'
    if [[ -n "${SOUND_TEST_MOSHI_PAIR_STRESS:-}" ]]; then
        grep -F 'SOUND_MOSHI_PAIR_STRESS chunks=' "$work/obs-$rate.log" | grep -F 'pass=1'
    fi
done
