#!/usr/bin/env bash
# Explicit, isolated build. No dependency downloads or OBS installation.
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
: "${RVC_ORT_INCLUDE:?qualified ORT headers}" "${RVC_ORT_LIBRARY:?qualified ORT GPU library}" "${RVC_BUILD_DIR:?private output directory}"
mkdir -p "$RVC_BUILD_DIR"
flags=(-std=c++17 -O2 -Wall -Wextra -Werror -I"$repo/src" -isystem "$RVC_ORT_INCLUDE")
libs=("$RVC_ORT_LIBRARY" -lfftw3f -Wl,-rpath,"$(dirname "$RVC_ORT_LIBRARY")")
"${CXX:-c++}" "${flags[@]}" "$repo/tests/verify-rvc-streaming-native-geometry.cpp" -o "$RVC_BUILD_DIR/geometry"
"$RVC_BUILD_DIR/geometry"
"${CXX:-c++}" "${flags[@]}" "$repo/tests/verify-rvc-retrieval-controls.cpp" -o "$RVC_BUILD_DIR/retrieval-controls"
"$RVC_BUILD_DIR/retrieval-controls"
"${CXX:-c++}" "${flags[@]}" "$repo/tests/verify-rvc-streaming-voice-manifest.cpp" -o "$RVC_BUILD_DIR/voice-manifest"
"$RVC_BUILD_DIR/voice-manifest"
"${CXX:-c++}" "${flags[@]}" "$repo/tests/verify-rvc-streaming-voice-rate.cpp" -o "$RVC_BUILD_DIR/voice-rate"
"$RVC_BUILD_DIR/voice-rate"
"${CXX:-c++}" "${flags[@]}" "$repo/tests/verify-rvc-streaming-mel.cpp" "${libs[@]}" -o "$RVC_BUILD_DIR/mel"
"${CXX:-c++}" "${flags[@]}" "$repo/tools/rvc-streaming-worker.cpp" "${libs[@]}" -lcrypto -ldl -o "$RVC_BUILD_DIR/rvc-streaming-worker"
"${CXX:-c++}" "${flags[@]}" "$repo/tests/verify-rvc-streaming-native-reference.cpp" "${libs[@]}" -o "$RVC_BUILD_DIR/reference"
