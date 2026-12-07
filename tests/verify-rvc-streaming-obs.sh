#!/usr/bin/env bash
# Real local CUDA qualification, separate from the running OBS installation.
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
: "${RVC_OBS_BUILD:?explicit experimental rvc+rvc_streaming build}" "${RVC_MODELS:?qualified split ONNX directory}" "${RVC_FIXTURES:?directory with fixture-44100.raw and fixture-48000.raw}"
build="$(realpath "$RVC_OBS_BUILD")"; models="$(realpath "$RVC_MODELS")"; fixtures="$(realpath "$RVC_FIXTURES")"
work=$(mktemp -d /tmp/rvc-streaming-obs.XXXXXX); echo "Evidence: $work"
mkdir -m 700 "$work/lease"
export LLL_GPU_INIT_LOCK_DIR="$work/lease" QT_QPA_PLATFORM=offscreen
unset SOUND_RVC_PRESSURE_TEST SOUND_RVC_LATE_TEST SOUND_RVC_LATE_REPEAT SOUND_RVC_LATE_TIMEOUT SOUND_RVC_LATE_NATIVE SOUND_RVC_RESTORE_TARGET SOUND_RVC_RESTORE_HELPER SOUND_RVC_RESTORE_FAULT SOUND_RVC_RESTORE_PENDING SOUND_RVC_RESTORE_MARKER SOUND_RVC_RESTORE_INDEXED SOUND_RVC_LIBRARY_TEST SOUND_RVC_TEST_CONFIG SOUND_RVC_IMPORT_TEST SOUND_RVC_IMPORT_CANCEL_TEST SOUND_RVC_CONTROLS_TEST SOUND_RVC_CONTROLS_FIXTURE SOUND_RVC_FIXTURE_SWAP SOUND_RVC_EXPECT_FAULT SOUND_RVC_RATE SOUND_RVC_TIMESTAMP_GAP SOUND_RVC_CRASH_RECOVER SOUND_RVC_STRESS_SECONDS SOUND_RVC_EXPECT_ADMISSION SOUND_EXPLICIT_RECOVERY_TEST
flags=(-std=gnu++17 -O2 -pthread -I"$(pkg-config --variable=includedir libobs)/obs")
read -ra libs <<< "$(pkg-config --libs libobs)"
"${CXX:-c++}" -std=c++17 -O2 -pthread -I"$repo/src" "$repo/tests/verify-rvc-streaming-host.cpp" -o "$work/host"
"$work/host"
"${CXX:-c++}" "${flags[@]}" "$repo/tests/verify-rvc-streaming-registration.cpp" "${libs[@]}" -o "$work/registration"
xvfb-run -a "$work/registration" "$build/live-latent-lab-sound.so" "$repo/data"
"${CXX:-c++}" "${flags[@]}" -DSOUND_RT_PROBE -rdynamic "$repo/tests/verify-rvc-streaming-obs.cpp" "${libs[@]}" -ldl -o "$work/probe"
run(){ local rate="$1" tag="$2"; shift 2; env SOUND_RVC_RATE="$rate" "$@" xvfb-run -a timeout 90 "$work/probe" "$build/live-latent-lab-sound.so" "$repo/data" "$build/sound-rvc-streaming-native" "$models" "$fixtures/fixture-$rate.raw" >"$work/$tag.log" 2>&1 || { tail -60 "$work/$tag.log"; return 1; }; grep -E 'RVC_STREAM_DRY_DELAY|RVC_OBS|RVC_TIMESTAMP_GAP|RVC_CRASH_RECOVER|EXPLICIT_RECOVERY|RVC_PIPELINE_COUNTS|RT_CALLBACK|SOUND_DISPATCH_TIMING' "$work/$tag.log"; }
# Exercise the cross-variant slot without loading two real neural engines.
"${CXX:-c++}" "${flags[@]}" "$repo/tests/verify-rvc-streaming-handoff.cpp" "${libs[@]}" -o "$work/handoff"
xvfb-run -a timeout 25 "$work/handoff" "$build/live-latent-lab-sound.so" "$repo/data" "$repo/tests/rvc-protocol-fixture.py" "$repo/tests/rvc-streaming-protocol-fixture.py" "$work/lease"
# Model revision transition with distinct deterministic wet markers.
mkdir "$work/rvc-fixture-voice-a" "$work/rvc-fixture-voice-b"
SOUND_RVC_RATE=48000 SOUND_RVC_FIXTURE_SWAP="$work/rvc-fixture-voice-b" xvfb-run -a timeout 40 "$work/probe" "$build/live-latent-lab-sound.so" "$repo/data" "$repo/tests/rvc-streaming-protocol-fixture.py" "$work/rvc-fixture-voice-a" "$fixtures/fixture-48000.raw" >"$work/model-swap.log" 2>&1 || { tail -60 "$work/model-swap.log"; exit 1; }
grep 'RVC_STREAM_SWAP' "$work/model-swap.log"
# The publisher must be visible to the fixture before the slow reply arrives.
mkdir "$work/rvc-fixture-pressure"
for mode in 0 1 default; do
 mkdir -m 700 "$work/pressure-$mode"
 cadence=(LLL_GPU_ADAPTIVE_CADENCE="$mode")
 if [[ "$mode" == default ]]; then cadence=(-u LLL_GPU_ADAPTIVE_CADENCE); fi
 env "${cadence[@]}" LLL_GPU_INIT_LOCK_DIR="$work/pressure-$mode" SOUND_RVC_RATE=48000 SOUND_RVC_PRESSURE_TEST=1 xvfb-run -a timeout 35 "$work/probe" "$build/live-latent-lab-sound.so" "$repo/data" "$repo/tests/rvc-streaming-protocol-fixture.py" "$work/rvc-fixture-pressure" "$fixtures/fixture-48000.raw" >"$work/pressure-$mode.log" 2>&1 || { tail -60 "$work/pressure-$mode.log";exit 1; }
 grep -E 'RVC_PRESSURE|RVC_PIPELINE_COUNTS|RT_CALLBACK' "$work/pressure-$mode.log"
done

# A complete late reply may reset in place; a partial/timed-out reply must
# retire the process. Repeated underruns share the same bounded budget.
mkdir "$work/rvc-fixture-late" "$work/rvc-fixture-late-repeat" "$work/rvc-fixture-late-timeout"
for variant in 48000 44100 repeat timeout; do
 rate=48000; target="$work/rvc-fixture-late"; extra=()
 case "$variant" in
  44100) rate=44100;;
  repeat) target="$work/rvc-fixture-late-repeat";extra=(SOUND_RVC_LATE_REPEAT=1);;
  timeout) target="$work/rvc-fixture-late-timeout";extra=(SOUND_RVC_LATE_TIMEOUT=1);;
 esac
 env SOUND_RVC_RATE="$rate" SOUND_RVC_LATE_TEST=1 "${extra[@]}" xvfb-run -a timeout 45 "$work/probe" "$build/live-latent-lab-sound.so" "$repo/data" "$repo/tests/rvc-streaming-protocol-fixture.py" "$target" "$fixtures/fixture-$rate.raw" >"$work/late-$variant.log" 2>&1 || { tail -60 "$work/late-$variant.log";exit 1; }
 grep -E 'RVC_LATE_RECOVERY|RVC_PIPELINE_COUNTS|RT_CALLBACK' "$work/late-$variant.log"
done

mkdir "$work/rvc-fixture-gpu-denied" "$work/rvc-fixture-slow"
for rate in 48000 44100; do
 target="$work/rvc-fixture-gpu-denied"; extra=()
 if [[ "$rate" == 44100 ]];then target="$work/rvc-fixture-slow";extra=(SOUND_RVC_RESTORE_PENDING=1);fi
 env SOUND_RVC_RATE="$rate" SOUND_RVC_RESTORE_TARGET="$target" SOUND_RVC_RESTORE_FAULT=gpu_headroom SOUND_RVC_RESTORE_MARKER=1 "${extra[@]}" xvfb-run -a timeout 50 "$work/probe" "$build/live-latent-lab-sound.so" "$repo/data" "$repo/tests/rvc-streaming-protocol-fixture.py" "$work/rvc-fixture-voice-a" "$fixtures/fixture-$rate.raw" >"$work/restore-$rate.log" 2>&1 || { tail -60 "$work/restore-$rate.log";exit 1; }
 grep -E 'RVC_RESTORE|RVC_PIPELINE_COUNTS|RT_CALLBACK' "$work/restore-$rate.log"
done

mkdir "$work/rvc-fixture-controls"
for rate in 44100 48000; do
 SOUND_RVC_RATE="$rate" SOUND_RVC_CONTROLS_TEST=1 SOUND_RVC_CONTROLS_FIXTURE=1 xvfb-run -a timeout 40 "$work/probe" "$build/live-latent-lab-sound.so" "$repo/data" "$repo/tests/rvc-streaming-protocol-fixture.py" "$work/rvc-fixture-controls" "$fixtures/fixture-$rate.raw" >"$work/controls-$rate.log" 2>&1 || { tail -60 "$work/controls-$rate.log"; exit 1; }
 grep -E 'RVC_LIVE_CONTROLS|RVC_PIPELINE_COUNTS|RT_CALLBACK' "$work/controls-$rate.log"
done

# Missing model fails before CUDA admission in the native child.
SOUND_RVC_EXPECT_FAULT=model_initialization xvfb-run -a timeout 30 "$work/probe" "$build/live-latent-lab-sound.so" "$repo/data" "$build/sound-rvc-streaming-native" "$work/missing-model" "$fixtures/fixture-48000.raw" >"$work/model-fault.log" 2>&1 || { tail -60 "$work/model-fault.log"; exit 1; }
grep 'RVC_STREAM_FAULT' "$work/model-fault.log"
run 48000 baseline-48000
run 44100 baseline-44100
run 48000 gap SOUND_RVC_TIMESTAMP_GAP=1
run 44100 retry SOUND_EXPLICIT_RECOVERY_TEST=1
run 48000 crash SOUND_RVC_CRASH_RECOVER=1
