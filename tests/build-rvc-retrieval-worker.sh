#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
: "${RVC_ORT_INCLUDE:?qualified ORT headers}" "${RVC_ORT_LIBRARY:?qualified ORT GPU library}" "${RVC_BUILD_DIR:?private output directory}"
mkdir -p "$RVC_BUILD_DIR"
flags=(-std=c++17 -O3 -Wall -Wextra -Werror -I"$repo/src" -isystem "$RVC_ORT_INCLUDE")
"${CXX:-c++}" "${flags[@]}" "$repo/tests/verify-rvc-retrieval.cpp" -o "$RVC_BUILD_DIR/probe"
"${CXX:-c++}" "${flags[@]}" -DRVC_STATIC_SESSION_SHAPES -DRVC_FCPE_PITCH -DRVC_RETRIEVAL "$repo/tools/rvc-streaming-worker.cpp" "$RVC_ORT_LIBRARY" -lfftw3f -lcrypto -ldl -Wl,-rpath,"$(dirname "$RVC_ORT_LIBRARY")" -o "$RVC_BUILD_DIR/rvc-retrieval-worker"
