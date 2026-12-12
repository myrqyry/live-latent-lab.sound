#!/usr/bin/env bash
# Local qualification only: no download, installation or provider registration.
set -euo pipefail
repo=$(cd "$(dirname "$0")/../.." && pwd)
base=$(realpath "${1:?Pass existing Moshi v0.8.0-beta qualification directory}")
out=$(realpath -m "${2:?Pass output executable path}")
runtime="$base/moshi-bin-linux-x64-v0.8.0-beta"
verify_checkout() {
    test "$(git -C "$1" rev-parse HEAD)" = "$2"
    git -C "$1" diff --quiet HEAD --
}
verify_checkout "$base/upstream" f1fabbd14a506076d4d0a9755811598220ee9e13
verify_checkout "$base/ggml-headers" 8cf09e9cd3c227ecb42aefc544c820b6c63a28f3
verify_checkout "$base/sentencepiece" 17d7580d6407802f85855d2cc9190634e2c95624
# The release library reports 8cf09e9c-dirty: the checked-out GGML
# headers match the base commit, not unpublished modifications.
c++ -std=c++20 -O2 -Wall -Wextra -I "$repo/src" \
    -I "$base/upstream/include" -I "$base/ggml-headers/include" \
    -I "$base/sentencepiece/src" "$repo/tools/moshi-worker/main.cpp" \
    "$runtime/libmoshi.so" "$runtime/libggml.so.0" "$runtime/libggml-base.so.0" \
    -Wl,-rpath,"$runtime" -o "$out"
