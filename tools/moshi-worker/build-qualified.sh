#!/usr/bin/env bash
# Local qualification only: no download, installation or provider registration.
set -euo pipefail
repo=$(cd "$(dirname "$0")/../.." && pwd)
base=$(realpath "${1:?Pass existing Moshi v0.8.0-beta qualification directory}")
out=$(realpath -m "${2:?Pass output executable path}")
runtime="$base/moshi-bin-linux-x64-v0.8.0-beta"
case "${3:-tts}" in tts) entry=main.cpp; extra=(-lcrypto);; stt) entry=stt.cpp; extra=(-lcrypto);; *) exit 2;; esac
verify_checkout() {
    test "$(git -C "$1" rev-parse HEAD)" = "$2"
    git -C "$1" diff --quiet HEAD --
}
verify_checkout "$base/upstream" f1fabbd14a506076d4d0a9755811598220ee9e13
verify_checkout "$base/ggml-headers" 8cf09e9cd3c227ecb42aefc544c820b6c63a28f3
verify_checkout "$base/sentencepiece" 17d7580d6407802f85855d2cc9190634e2c95624
# The release library reports 8cf09e9c-dirty: the checked-out GGML
# headers match the base commit, not unpublished modifications.
# Build only the small patched Moshi library, against the same release
# GGML and SentencePiece libraries. Never replace the upstream binary.
dir=$(dirname "$out")
lib="$dir/libmoshi-loam.so"
test -d "$dir"
test ! -e "$out" && test ! -e "$lib"
work=$(mktemp -d "$dir/.moshi-build.XXXXXX")
trap 'rm -rf -- "$work"' EXIT
mkdir "$work/source"
git -C "$base/upstream" archive HEAD | tar -x -C "$work/source"
patch --batch --forward -d "$work/source" -p1 < "$repo/tools/moshi-worker/utterance-reset.patch"
src="$work/source"
c++ -std=c++20 -O2 -fPIC -shared -I "$src/include" \
    -I "$base/ggml-headers/include" -I "$base/sentencepiece/src" \
    "$src/src/moshi.cpp" "$src/src/json.cpp" "$src/src/safetensor.cpp" \
    "$runtime/libggml.so.0" "$runtime/libggml-base.so.0" "$runtime/libsentencepiece.so.0" \
    -Wl,-rpath,"$runtime" -Wl,-soname,libmoshi-loam.so -o "$work/libmoshi-loam.so"
c++ -std=c++20 -O2 -Wall -Wextra -I "$repo/src" \
    -I "$src/include" -I "$base/ggml-headers/include" -I "$base/sentencepiece/src" \
    "$repo/tools/moshi-worker/$entry" "$work/libmoshi-loam.so" \
    "$runtime/libggml.so.0" "$runtime/libggml-base.so.0" \
    "${extra[@]}" -Wl,-rpath,'$ORIGIN':"$runtime" -o "$work/moshi-resident"
mv -n "$work/libmoshi-loam.so" "$lib"
mv -n "$work/moshi-resident" "$out"
