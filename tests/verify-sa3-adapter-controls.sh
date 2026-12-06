#!/usr/bin/env bash
# Real CUDA and staged OBS acceptance; test-only LoRA, no active OBS changes.
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
: "${SOUND_SA3_SOURCE:?Set pinned SA3 checkout}"
: "${SOUND_SA3_STAGE:?Set staged Sound plugin directory}"
: "${SOUND_SA3_MODELS:?Set verified model directory}"
test "$(git -C "$SOUND_SA3_SOURCE" rev-parse HEAD)" = 89f8f2a2a3faf64a39bff9d2b58aa0ab5699c437
test "$(git -C "$SOUND_SA3_SOURCE/ggml" rev-parse HEAD)" = 4789417a650f598c3fa70cfe59f9544d15d81a7a
runtime="$SOUND_SA3_STAGE/bin/64bit/sa3-runtime"
(cd "$runtime"; sha256sum -c SHA256SUMS)
work="$(mktemp -d /tmp/sound-sa3-controls.XXXXXX)"
trap 'rm -rf "$work"' EXIT
base="$runtime/libsa3-cuda-4789417a-ggml-base.so.0.29.0"
"${CXX:-c++}" -std=c++17 -O2 -I"$SOUND_SA3_SOURCE/ggml/include" "$root/tests/make-sa3-test-adapter.cpp" "$base" -Wl,-rpath,"$runtime" -o "$work/make-adapter"
"$work/make-adapter" "$SOUND_SA3_MODELS/stable-audio-3-small-music-dit-0.5B-v1.0-Q4_K_M.gguf" "$work/test-only.gguf"
"${CC:-cc}" -std=c11 -O2 -Wall -Wextra -I"$SOUND_SA3_SOURCE/src" "$root/tests/verify-sa3-adapter-controls.c" -ldl -lm -o "$work/native"
env -u LD_LIBRARY_PATH SA3_FLASH_ATTN=0 timeout 90 "$work/native" "$runtime/libsa3.so" "$SOUND_SA3_MODELS" "$work/test-only.gguf" > "$work/native.log" 2>&1 || { cat "$work/native.log"; exit 1; }
grep -F '[sa3] backend: CUDA0' "$work/native.log"
grep -F 'SA3_ADAPTER_CONTROL_DELTA' "$work/native.log"
grep -Fx 'SA3_ADAPTER_CONTROLS_PASS=1' "$work/native.log"
inc="$(pkg-config --variable=includedir libobs)/obs"
"${CXX:-c++}" -std=c++17 -O2 -pthread -I"$inc" "$root/tests/verify-sa3-adapter-obs.cpp" $(pkg-config --libs libobs) -o "$work/obs"
mkdir "$work/home"
HOME="$work/home" QT_QPA_PLATFORM=offscreen xvfb-run -a timeout 120 "$work/obs" "$SOUND_SA3_STAGE/bin/64bit/live-latent-lab-sound.so" "$SOUND_SA3_STAGE/data" "$SOUND_SA3_MODELS" "$work/test-only.gguf" > "$work/obs.log" 2>&1 || { cat "$work/obs.log"; exit 1; }
grep -F '[sa3] backend: CUDA0' "$work/obs.log"
grep -F 'SA3_ADAPTER_OBS_AUDIO' "$work/obs.log"
grep -Fx 'SA3_ADAPTER_OBS fields=1 pass=1' "$work/obs.log"
