#!/usr/bin/env bash
# Explicit local experiment: compare identical worker sources with/without
# ORT dimension overrides. No installation or changes to the standard target.
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
: "${RVC_ORT_INCLUDE:?qualified ORT headers}" "${RVC_ORT_LIBRARY:?qualified ORT GPU library}" "${RVC_BUILD_DIR:?private output directory}"
mkdir -p "$RVC_BUILD_DIR"
flags=(-std=c++17 -O2 -Wall -Wextra -Werror -I"$repo/src" -isystem "$RVC_ORT_INCLUDE")
libs=("$RVC_ORT_LIBRARY" -lfftw3f -lcrypto -ldl -Wl,-rpath,"$(dirname "$RVC_ORT_LIBRARY")")
"${CXX:-c++}" "${flags[@]}" "$repo/tests/verify-rvc-session-shapes.cpp" "$RVC_ORT_LIBRARY" -Wl,-rpath,"$(dirname "$RVC_ORT_LIBRARY")" -o "$RVC_BUILD_DIR/shapes-test"
"${CXX:-c++}" "${flags[@]}" "$repo/tools/rvc-streaming-worker.cpp" "${libs[@]}" -o "$RVC_BUILD_DIR/rvc-baseline-worker"
"${CXX:-c++}" "${flags[@]}" -DRVC_STATIC_SESSION_SHAPES "$repo/tools/rvc-streaming-worker.cpp" "${libs[@]}" -o "$RVC_BUILD_DIR/rvc-shapes-worker"
echo 'Built baseline, shape candidate and session contract test.'
