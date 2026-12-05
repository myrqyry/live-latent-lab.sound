#!/usr/bin/env bash
# Explicit local pitch comparison. Does not install or change default targets.
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
: "${RVC_ORT_INCLUDE:?qualified ORT headers}" "${RVC_ORT_LIBRARY:?qualified ORT GPU library}" "${RVC_BUILD_DIR:?private output directory}"
mkdir -p "$RVC_BUILD_DIR"
flags=(-std=c++17 -O2 -Wall -Wextra -Werror -I"$repo/src" -isystem "$RVC_ORT_INCLUDE")
libs=("$RVC_ORT_LIBRARY" -lfftw3f -lcrypto -ldl -Wl,-rpath,"$(dirname "$RVC_ORT_LIBRARY")")
"${CXX:-c++}" "${flags[@]}" "$repo/tests/verify-rvc-fcpe-pitch.cpp" -o "$RVC_BUILD_DIR/pitch"
"$RVC_BUILD_DIR/pitch"
"${CXX:-c++}" "${flags[@]}" -DRVC_STATIC_SESSION_SHAPES "$repo/tools/rvc-streaming-worker.cpp" "${libs[@]}" -o "$RVC_BUILD_DIR/rvc-rmvpe-worker"
"${CXX:-c++}" "${flags[@]}" -DRVC_STATIC_SESSION_SHAPES -DRVC_FCPE_PITCH "$repo/tools/rvc-streaming-worker.cpp" "${libs[@]}" -o "$RVC_BUILD_DIR/rvc-fcpe-worker"
echo 'Built explicit FCPE and RMVPE comparison workers.'
