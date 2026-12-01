#!/usr/bin/env bash
# Local model-backed transition acceptance, no OBS profile changes.
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
: "${SOUND_SA3_STAGE:?Set Sound staging directory}"
: "${SOUND_SA3_MODELS:?Set verified local SA3 model directory}"
work="$(mktemp -d /tmp/sound-sa3-prompt-test.XXXXXX)"
trap 'rm -rf "$work"' EXIT
"${CXX:-c++}" -std=c++17 -O2 -I"$root/src" "$root/tests/verify-sa3-prompt-envelope.cpp" -o "$work/envelope"
"$work/envelope"
inc="$(pkg-config --variable=includedir libobs)/obs"
"${CXX:-c++}" -std=c++17 -O2 -pthread -I"$inc" "$root/tests/verify-sa3-prompt-obs.cpp" $(pkg-config --libs libobs) -o "$work/probe"
mkdir "$work/home"
HOME="$work/home" QT_QPA_PLATFORM=offscreen xvfb-run -a timeout 120 "$work/probe" "$SOUND_SA3_STAGE/bin/64bit/live-latent-lab-sound.so" "$SOUND_SA3_STAGE/data" "$SOUND_SA3_MODELS" >"$work/log" 2>&1 || { cat "$work/log"; exit 1; }
grep -F 'SA3_PROMPT_OBS pass=1' "$work/log"
