#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "$1")"
python="$(realpath -s "$2")"
source="$(realpath "$3")"
library="$(realpath "$4")"
scylla="$(realpath "$5")"
work="$(mktemp -d /tmp/sound-scylla-dock.XXXXXX)"
generation=v2
worker_dir=lll-sound-scylla
if [[ "${SOUND_SCYLLA_TEST_V4:-}" == 1 ]]; then generation=v4;worker_dir=lll-sound-scylla-v4;fi
pid=""
cleanup(){ if [[ -n "$pid" ]]; then kill "$pid" 2>/dev/null || true; wait "$pid" 2>/dev/null || true; fi; rm -rf "$work"; }
trap cleanup EXIT
mkdir -m700 "$work/$worker_dir" "$work/designs" "$work/bin"
export XDG_RUNTIME_DIR="$work"
export PYTHONPATH="$scylla"
export SCYLLA_DOCK_TEST_DIR="$work"
# Isolate only the playback process boundary. The worker renders real WAVs.
printf '#!/bin/sh\ncp "$1" "$SCYLLA_DOCK_TEST_DIR/audition.wav"\n' >"$work/bin/paplay"
chmod +x "$work/bin/paplay"
if [[ "${SOUND_TEST_MANAGED_SCYLLA:-0}" == 1 ]]; then
    mkdir -p "$work/assets/scylla"
    ln -s "$source" "$work/assets/scylla/$generation"
    export SOUND_TEST_MANAGED_READER_ASSETS="$work/assets"
    export SOUND_TEST_SCYLLA_DESIGNS="$work/designs" SOUND_TEST_SCYLLA_SCRATCH="${SOUND_SCYLLA_PREVIEW_ROOT:-$work}"
else
"$python" "$repo/tools/scylla_tts_worker.py" --bundle "$source" --library "$library" --design-dir "$work/designs" --generation "$generation" --preview-root "${SOUND_SCYLLA_PREVIEW_ROOT:-$work}" --socket "$work/$worker_dir/speech.sock" >"$work/worker.log" 2>&1 & pid=$!
for i in $(seq 1 100);do [[ -S "$work/$worker_dir/speech.sock" ]]&&break;kill -0 "$pid";sleep .1;done
test -S "$work/$worker_dir/speech.sock"
fi
inc="$(pkg-config --variable=includedir libobs)/obs"
"${CXX:-c++}" -O2 -fPIC -pthread -I"$inc" -I"$repo/src" "$repo/tests/verify-scylla-dock.cpp" $(pkg-config --cflags Qt6Widgets Qt6Test libcurl) -std=c++17 $(pkg-config --libs Qt6Widgets Qt6Test libobs libcurl) -o "$work/test"
data="$repo/data"
if [[ -n "${SOUND_SCYLLA_PACKAGE:-}" ]]; then data="${SOUND_SCYLLA_PACKAGE%/reader-runtime}"; fi
PATH="$work/bin:$PATH" QT_QPA_PLATFORM=offscreen xvfb-run -a timeout 210 "$work/test" "$module" "$data" "$work" >"$work/test.log" 2>&1 || { cat "$work/test.log"; if [[ -n "$pid" ]]; then cat "$work/worker.log"; fi;exit 1; }
if [[ "${SOUND_TEST_MANAGED_SCYLLA:-0}" == 1 ]]; then
    grep -E 'SCYLLA_DOCK_MANAGED pid=[1-9][0-9]* shared=1 async=1 rendered=1 playback=1 saved=1 applied=1 same=1 mismatch=1' "$work/test.log"
    expected=$(sed -n 's/^SCYLLA_DOCK_MANAGED pid=\([0-9]*\).*/\1/p' "$work/test.log")
    [[ "$(grep -c "SOUND_SCYLLA_DOCK_ROUTE pid=$expected$" "$work/test.log")" == 3 ]]
    [[ "$(grep -c 'SOUND_MANAGED_READER_READY pid=' "$work/test.log")" == 1 ]]
    grep SCYLLA_DOCK_MANAGED_REAPED=1 "$work/test.log"
elif [[ "$generation" == v4 ]];then
    grep SCYLLA_DOCK_V4_GENERATION=1 "$work/test.log"
else
grep 'SCYLLA_DOCK async=1 rendered=1 metrics=1 isolated=1 playback=1 saved=1 ready=1 applied=1 exclusive=1 cancelled=1' "$work/test.log"
grep "SCYLLA_DOCK_FEEDBACK=1 VARIATIONS=1" "$work/test.log"
grep SCYLLA_DOCK_PROFILE_REVIEW=1 "$work/test.log"
grep SCYLLA_DOCK_COLLECTION=1 "$work/test.log"
grep SCYLLA_DOCK_EDITOR_CONTRACT=1 "$work/test.log"
grep SCYLLA_DOCK_WEIGHT_EDIT=1 "$work/test.log"
grep SCYLLA_DOCK_EXPORT=1 "$work/test.log"
grep SCYLLA_DOCK_EXPRESSIVE_AUDITION=1 "$work/test.log"
fi
grep SCYLLA_DOCK_PASS=1 "$work/test.log"
if [[ -n "$pid" ]]; then grep SOUND_SCYLLA_WORKER_READY "$work/worker.log"; fi
