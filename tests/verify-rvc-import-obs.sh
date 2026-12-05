#!/usr/bin/env bash
# Real isolated libobs import qualification. Output must be a NEW local directory.
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
: "${RVC_OBS_BUILD:?explicit experimental rvc+rvc_streaming build}" "${RVC_IMPORT_BASE_WORKER:?qualified existing helper}" "${RVC_IMPORT_BASE_MODEL:?existing package}" "${RVC_FIXTURES:?speech fixtures}" "${RVC_IMPORT_OUTPUT:?new output directory}" "${RVC_IMPORT_PYTHON:?qualified Python}" "${RVC_IMPORT_CHECKPOINT:?trusted checkpoint}" "${RVC_IMPORT_SHARED:?qualified shared graphs}" "${RVC_IMPORT_WORKER:?matching preparation helper}"
[[ ! -e "$RVC_IMPORT_OUTPUT" && ! -L "$RVC_IMPORT_OUTPUT" && ! -e "$RVC_IMPORT_OUTPUT-cancelled" && ! -L "$RVC_IMPORT_OUTPUT-cancelled" ]]
work=$(mktemp -d /tmp/rvc-import-obs-test.XXXXXX)
echo "Evidence: $work"
mkdir -m 700 "$work/lease"
"${CXX:-c++}" -std=c++17 -O2 -pthread -Wall -Wextra -Werror -I"$repo/src" "$repo/tests/verify-rvc-import-job.cpp" -o "$work/job"
"$work/job" "$repo/tests/rvc-import-job-fixture.py"
cmake --install "$RVC_OBS_BUILD" --prefix "$work/stage" >"$work/stage.log"
data=$(find "$work/stage" -type d -name rvc-import -print -quit)
[[ -n "$data" ]]; data=$(dirname "$data")
"${CXX:-c++}" -std=gnu++17 -O2 -pthread -DSOUND_RT_PROBE -rdynamic -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/tests/verify-rvc-streaming-obs.cpp" $(pkg-config --libs libobs) -ldl -o "$work/probe"
unset SOUND_RVC_PRESSURE_TEST SOUND_RVC_LATE_TEST SOUND_RVC_LATE_REPEAT SOUND_RVC_LATE_TIMEOUT SOUND_RVC_LATE_NATIVE SOUND_RVC_RESTORE_TARGET SOUND_RVC_RESTORE_HELPER SOUND_RVC_RESTORE_FAULT SOUND_RVC_RESTORE_PENDING SOUND_RVC_RESTORE_MARKER SOUND_RVC_RESTORE_INDEXED SOUND_RVC_LIBRARY_TEST SOUND_RVC_TEST_CONFIG SOUND_RVC_CONTROLS_TEST SOUND_RVC_CONTROLS_FIXTURE SOUND_RVC_FIXTURE_SWAP SOUND_RVC_EXPECT_FAULT SOUND_RVC_TIMESTAMP_GAP SOUND_RVC_CRASH_RECOVER SOUND_RVC_STRESS_SECONDS SOUND_RVC_EXPECT_ADMISSION SOUND_EXPLICIT_RECOVERY_TEST
rate="${SOUND_RVC_RATE:-48000}"
free=$(nvidia-smi --query-gpu=memory.free --format=csv,noheader,nounits | head -1)
if ((free<5000));then echo "GPU preflight skipped: ${free} MiB free";exit 2;fi
env -u LD_LIBRARY_PATH LLL_GPU_INIT_LOCK_DIR="$work/lease" QT_QPA_PLATFORM=offscreen SOUND_RVC_RATE="$rate" SOUND_RVC_IMPORT_TEST=1 SOUND_RVC_IMPORT_CANCEL_TEST=1 xvfb-run -a timeout 110 "$work/probe" "$RVC_OBS_BUILD/live-latent-lab-sound.so" "$data" "$RVC_IMPORT_BASE_WORKER" "$RVC_IMPORT_BASE_MODEL" "$RVC_FIXTURES/fixture-$rate.raw" >"$work/obs.log" 2>&1 || { tail -70 "$work/obs.log"; exit 1; }
grep -E 'RVC_OBS_IMPORT|RVC_STREAM_DRY|RVC_PIPELINE|RT_CALLBACK' "$work/obs.log"
