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
python3 "$repo/tools/spectral_tts_worker.py" --renderer "$renderer" --bank "$bank" --dictionary "$dictionary" --socket "$work/lll-sound-spectral/speech.sock" "${args[@]}" >"$work/worker.log" 2>&1 & pid=$!
for i in $(seq 1 100);do [[ -S "$work/lll-sound-spectral/speech.sock" ]]&&break;kill -0 "$pid";sleep .1;done
test -S "$work/lll-sound-spectral/speech.sock"
inc="$(pkg-config --variable=includedir libobs)/obs"
"${CXX:-c++}" -std=gnu++17 -O2 -pthread -I"$inc" "$repo/tests/verify-tts-obs.cpp" $(pkg-config --libs libobs) -o "$work/probe"
QT_QPA_PLATFORM=offscreen xvfb-run -a timeout 90 "$work/probe" "$module" "$repo/data" "$backend" "$voice" >"$work/obs.log" 2>&1 || { cat "$work/obs.log" "$work/worker.log";exit 1; }
if [[ "$backend" == spectral_vocal ]]; then
  grep -E 'SOUND_VOCAL_OBS .*pass=1' "$work/obs.log"
else
  grep -E 'SOUND_SPECTRAL_OBS speed=1 approximation=1 cancel_recover=1|SOUND_TTS_REAL_OBS backend=spectral.*pass=1' "$work/obs.log"
fi
grep SOUND_SPECTRAL_WORKER_READY "$work/worker.log"
