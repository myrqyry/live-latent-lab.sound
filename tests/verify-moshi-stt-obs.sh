#!/usr/bin/env bash
# Actual isolated libobs paced input; no microphone, install, or downloads.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
module=$(realpath "$1")
data=$(realpath "$2")
worker=$(realpath "$3")
runtime=$(realpath "$4")
models=$(realpath "$5")
fixture=$(realpath "$6")
work=$(realpath "$7")
test -d "$work"
c++ -std=gnu++17 -O2 -pthread -I"$(pkg-config --variable=includedir libobs)/obs" "$root/tests/verify-stt-nemotron-obs.cpp" $(pkg-config --libs libobs) -o "$work/probe"
for rate in 48000 44100;do
    ffmpeg -v error -n -i "$fixture" -ar "$rate" -ac 1 -f f32le "$work/fixture-$rate.raw"
    SOUND_TEST_MOSHI_WORKER="$worker" LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 110 "$work/probe" "$module" "$data" "$models" "$work/fixture-$rate.raw" "$rate" "$runtime" >"$work/obs-$rate.log" 2>&1 || { tail -45 "$work/obs-$rate.log";exit 1; }
    grep -E 'SOUND_STT_(MOSHI|REAL|FIXTURE_TEXT|LIFECYCLE|INITIAL_READY)' "$work/obs-$rate.log"
    grep -F 'SOUND_STT_REAL' "$work/obs-$rate.log" | grep -F 'pass=1'
done
