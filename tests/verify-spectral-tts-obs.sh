#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "$1")"
renderer="$(realpath "$2")"
bank="$(realpath "$3")"
dictionary="$(realpath "$4")"
backend="${5:-spectral}"
[[ "$backend" == spectral || "$backend" == spectral_vocal ]]
args=()
if [[ "$backend" == spectral_vocal ]]; then args+=(--pitched-renderer "$(realpath "$6")"); fi
voice="${7:-default}"
if [[ "$voice" == gotrax ]]; then args+=(--gotrax-bank "$(realpath "$8")"); fi
[[ "$voice" == default || "$voice" == gotrax ]]
work="$(mktemp -d /tmp/sound-spectral-obs.XXXXXX)"
pid=""
cleanup(){ if [[ -n "$pid" ]]; then kill "$pid" 2>/dev/null || true; wait "$pid" 2>/dev/null || true; fi; rm -rf "$work"; }
trap cleanup EXIT
mkdir -m700 "$work/lll-sound-spectral"
export XDG_RUNTIME_DIR="$work"
data="$repo/data"
if [[ -n "${SOUND_SPECTRAL_PACKAGE:-}" ]]; then
    pack="$SOUND_SPECTRAL_PACKAGE"
    data="${pack%/reader-runtime}"
    test -x "$pack/run-spectral" || { echo SOUND_SPECTRAL_PACK_MISSING=1; exit 1; }
    test -x "$pack/spectral-native/text-voice"
    test -x "$pack/spectral-native/pitched-score"
    test -s "$pack/spectral-native/LOCAL-ONLY.txt"
    if find "$pack/spectral-native" -type f \( -name '*.plgfmt' -o -name '*.rep' -o -name '*.wav' \) -print -quit | grep -q .; then exit 1; fi
    mkdir -p "$work/assets/spectral"
    ln -s "$bank" "$work/assets/spectral/bank.plgfmt"
    ln -s "$dictionary" "$work/assets/spectral/cmudict.rep"
    if [[ "$voice" == gotrax ]]; then ln -s "$(realpath "$8")" "$work/assets/spectral/gotrax.plgfmt"; fi
    export SOUND_TEST_MANAGED_READER_ASSETS="$work/assets"
else
python3 "$repo/tools/spectral_tts_worker.py" --renderer "$renderer" --bank "$bank" --dictionary "$dictionary" --socket "$work/lll-sound-spectral/speech.sock" "${args[@]}" >"$work/worker.log" 2>&1 & pid=$!
for i in $(seq 1 100);do [[ -S "$work/lll-sound-spectral/speech.sock" ]]&&break;kill -0 "$pid";sleep .1;done
test -S "$work/lll-sound-spectral/speech.sock"
fi
inc="$(pkg-config --variable=includedir libobs)/obs"
"${CXX:-c++}" -std=gnu++17 -O2 -pthread -I"$inc" "$repo/tests/verify-tts-obs.cpp" $(pkg-config --libs libobs) -o "$work/probe"
QT_QPA_PLATFORM=offscreen xvfb-run -a timeout 90 "$work/probe" "$module" "$data" "$backend" "$voice" >"$work/obs.log" 2>&1 || { cat "$work/obs.log"; if [[ -n "$pid" ]]; then cat "$work/worker.log"; fi;exit 1; }
if [[ "$backend" == spectral_vocal ]]; then
  grep -E 'SOUND_VOCAL_OBS .*pass=1' "$work/obs.log"
else
  grep -E 'SOUND_SPECTRAL_OBS speed=1 approximation=1 cancel_recover=1|SOUND_TTS_REAL_OBS backend=spectral.*pass=1' "$work/obs.log"
fi
if [[ -n "$pid" ]]; then
    grep SOUND_SPECTRAL_WORKER_READY "$work/worker.log"
else
    grep -E 'SOUND_MANAGED_READER_SHARED .*pass=1|SOUND_MANAGED_SPECTRAL_VOCAL_SHARED .*pass=1' "$work/obs.log"
    grep -F 'SOUND_MANAGED_READER_REAPED pass=1' "$work/obs.log"
    [[ "$(grep -c 'SOUND_MANAGED_READER_READY pid=' "$work/obs.log")" == 1 ]]
fi
