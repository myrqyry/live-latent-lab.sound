#!/usr/bin/env bash
# Lightweight standalone qualification of the pinned, dependency-free beat primitive.
set -euo pipefail
: "${BROSOUNDML_SOURCE:?choose a local brosoundml checkout}"
: "${BROSOUNDML_SCREEN_BUILD:?choose a new scratch directory}"
test "$(git -C "$BROSOUNDML_SOURCE" rev-parse HEAD)" = fc2d58f187d5c6397b33b22cc2bc9d5b1bbe316e
git -C "$BROSOUNDML_SOURCE" diff --quiet HEAD -- include/brosoundml/beat.h src/beat.cpp tests/test_beat.cpp
mkdir "$BROSOUNDML_SCREEN_BUILD"
"${CXX:-c++}" -std=c++20 -O2 -Wall -Wextra -Werror -I"$BROSOUNDML_SOURCE/include" \
 "$BROSOUNDML_SOURCE/src/beat.cpp" "$BROSOUNDML_SOURCE/tests/test_beat.cpp" -o "$BROSOUNDML_SCREEN_BUILD/beat"
"$BROSOUNDML_SCREEN_BUILD/beat"
