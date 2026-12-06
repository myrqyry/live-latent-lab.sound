#!/usr/bin/env bash
# Reuse a completed native Linux CUDA build; no fetching or system installation.
set -euo pipefail
: "${BROSOUNDML_SOURCE:?choose pinned checkout}"
: "${BROSOUNDML_BUILD:?choose completed CUDA build}"
: "${BROSOUNDML_SPEECH:?choose trusted PCM16 WAV}"
: "${BROSOUNDML_RAVE_DIR:?choose converted RAVE directory}"
: "${BROSOUNDML_SCREEN_BUILD:?choose new scratch directory}"
test "$(git -C "$BROSOUNDML_SOURCE" rev-parse HEAD)" = fc2d58f187d5c6397b33b22cc2bc9d5b1bbe316e
# This gate is specific to the noncommercial magnets checkpoint, not all RAVE models.
printf '%s  %s\n' 8358c68ed1a27c956d46febed4230cdb19ad92221440536d4822e9ebfdc02df9 "$BROSOUNDML_RAVE_DIR/config.json" \
 59b4eea19d5a1cbe922d42e8b0c69dcf4b7f9afc51677b48a245d83d6291da69 "$BROSOUNDML_RAVE_DIR/model.safetensors" | sha256sum -c -
repo="$(cd "$(dirname "$0")/.." && pwd)"
mkdir "$BROSOUNDML_SCREEN_BUILD"
# The archive order follows the upstream native test link. GPU runtime is
# built in; this probe intentionally requires CUDA for real RAVE inference.
b="$BROSOUNDML_BUILD"; d="$b/_deps"
"${CXX:-c++}" -std=c++20 -O2 -Wall -Wextra -Werror \
 -I"$BROSOUNDML_SOURCE/include" -I"$d/brotensor-src/include" -I"$d/bromath-src/include" \
 "$repo/tests/probe-brosoundml-rave-context.cpp" "$b/libbrosoundml.a" \
 "$d/brolm-build/libbrolm.a" "$d/broimage-build/libbroimage.a" \
 -Wl,--whole-archive "$d/brotensor-build/libbrotensor_cpu.a" "$d/brotensor-build/libbrotensor_cuda.a" -Wl,--no-whole-archive \
 "$d/brotensor-build/libbrotensor_core.a" "$d/broimage-build/libstb_image.a" \
 -ljpeg "$d/broimage-build/libbasisu_transcoder.a" -lgomp -pthread "$d/brass-build/libbrass.a" -ldl -lm \
 -o "$BROSOUNDML_SCREEN_BUILD/listen"
"$BROSOUNDML_SCREEN_BUILD/listen" "$BROSOUNDML_RAVE_DIR" "$BROSOUNDML_SPEECH" "$BROSOUNDML_SCREEN_BUILD/audio"
