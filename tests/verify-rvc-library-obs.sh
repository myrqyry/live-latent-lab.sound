#!/usr/bin/env bash
# Isolated live catalog qualification. Does not touch production preferences.
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
: "${RVC_OBS_BUILD:?experimental streaming RVC build}" "${RVC_IMPORT_BASE_WORKER:?existing qualified helper}" "${RVC_IMPORT_BASE_MODEL:?existing qualified package}" "${RVC_FIXTURES:?speech fixture directory}" "${RVC_LIBRARY_RAW:?checkpoint directory}" "${RVC_LIBRARY_PREPARED:?prepared directory}" "${RVC_LIBRARY_CHECKPOINT:?expected discovered checkpoint}" "${RVC_LIBRARY_INDEX:?expected same-name index}" "${RVC_LIBRARY_PACKAGE:?expected indexed package}" "${RVC_LIBRARY_RMVPE:?RMVPE helper}" "${RVC_LIBRARY_FCPE:?FCPE helper}" "${RVC_LIBRARY_RETRIEVAL:?updated retrieval helper}" "${RVC_LIBRARY_PYTHON:?local preparation interpreter}" "${RVC_LIBRARY_SHARED:?qualified shared models}" "${RVC_LIBRARY_TEMPLATE:?40 kHz template}" "${RVC_LIBRARY_FCPE_MODEL:?pinned FCPE model}"
work=$(mktemp -d /tmp/rvc-library-obs.XXXXXX)
echo "Evidence: $work"
mkdir -m 700 "$work/lease" "$work/config"
"${CXX:-c++}" -std=c++17 -O2 -pthread -Wall -Wextra -Werror -I"$repo/src" -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/tests/verify-rvc-library.cpp" $(pkg-config --libs libobs) -o "$work/catalog"
"$work/catalog"
cmake --install "$RVC_OBS_BUILD" --prefix "$work/stage" >"$work/stage.log"
data=$(find "$work/stage" -type d -name rvc-import -print -quit)
[[ -n "$data" ]];data=$(dirname "$data")
"${CXX:-c++}" -std=gnu++17 -O2 -pthread -DSOUND_RT_PROBE -rdynamic -I"$(pkg-config --variable=includedir libobs)/obs" "$repo/tests/verify-rvc-streaming-obs.cpp" $(pkg-config --libs libobs) -ldl -o "$work/probe"
unset SOUND_RVC_PRESSURE_TEST SOUND_RVC_LATE_TEST SOUND_RVC_LATE_REPEAT SOUND_RVC_LATE_TIMEOUT SOUND_RVC_LATE_NATIVE SOUND_RVC_RESTORE_TARGET SOUND_RVC_RESTORE_HELPER SOUND_RVC_RESTORE_FAULT SOUND_RVC_RESTORE_PENDING SOUND_RVC_RESTORE_MARKER SOUND_RVC_RESTORE_INDEXED SOUND_RVC_IMPORT_TEST SOUND_RVC_IMPORT_CANCEL_TEST SOUND_RVC_CONTROLS_TEST SOUND_RVC_CONTROLS_FIXTURE SOUND_RVC_FIXTURE_SWAP SOUND_RVC_EXPECT_FAULT SOUND_RVC_TIMESTAMP_GAP SOUND_RVC_CRASH_RECOVER SOUND_RVC_STRESS_SECONDS SOUND_RVC_EXPECT_ADMISSION SOUND_EXPLICIT_RECOVERY_TEST
rate="${SOUND_RVC_RATE:-48000}"
free=$(nvidia-smi --query-gpu=memory.free --format=csv,noheader,nounits | head -1)
if ((free<5000));then echo "GPU preflight skipped: ${free} MiB free";exit 2;fi
env -u LD_LIBRARY_PATH LLL_GPU_INIT_LOCK_DIR="$work/lease" QT_QPA_PLATFORM=offscreen SOUND_RVC_RATE="$rate" SOUND_RVC_LIBRARY_TEST=1 SOUND_RVC_TEST_CONFIG="$work/config" xvfb-run -a timeout 210 "$work/probe" "$RVC_OBS_BUILD/live-latent-lab-sound.so" "$data" "$RVC_IMPORT_BASE_WORKER" "$RVC_IMPORT_BASE_MODEL" "$RVC_FIXTURES/fixture-$rate.raw" >"$work/obs.log" 2>&1 || { tail -70 "$work/obs.log";exit 1; }
grep -E 'RVC_LIBRARY_VARIANT|RVC_LIBRARY_QUALIFY|RVC_LIBRARY_PRECISION|RVC_PREFLIGHT|RVC_OBS_LIBRARY|RVC_STREAM_DRY|RVC_PIPELINE|RT_CALLBACK' "$work/obs.log"
