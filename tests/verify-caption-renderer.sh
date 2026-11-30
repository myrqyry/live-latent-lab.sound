#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
work="$(mktemp -d /tmp/sound-caption-renderer.XXXXXX)"
trap 'rm -rf "$work"' EXIT
"${CXX:-c++}" -std=c++17 -O2 -I"$root/src" -I"$(pkg-config --variable=includedir libobs)/obs" $(pkg-config --cflags freetype2) "$root/tests/verify-caption-renderer.cpp" "$root/src/framework/text_renderer.cpp" -o "$work/test" $(pkg-config --libs libobs freetype2)
mkdir "$work/home"
(cd "$work/home" && HOME="$PWD" XDG_CONFIG_HOME="$PWD" LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a "$work/test" "${SOUND_TEST_FONT:-/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf}")
