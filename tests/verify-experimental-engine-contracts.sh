#!/usr/bin/env bash
# Valid synthetic graph and audio fixtures only. No downloads or plugin install.
set -euo pipefail
if [[ $# != 3 ]]; then
    echo "Usage: bash $0 <ORT SDK root> <pocketfft header directory> <Python with onnx>" >&2
    exit 2
fi
ort="$(realpath "$1")"
fft="$(realpath "$2")"
python="$(realpath -s "$3")"
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
scratch="$(mktemp -d)"
trap 'rm -rf -- "$scratch"' EXIT
"$python" -B "$root/tests/generate-experimental-engine-fixtures.py" "$scratch/fixtures"
read -r -a obs_libs <<< "$(pkg-config --libs libobs)"
read -r -a obs_includes <<< "$(pkg-config --cflags-only-I libobs)"
obs_includes+=("-I$(pkg-config --variable=includedir libobs)/obs")
"${CXX:-c++}" -std=c++17 -O1 -g -fno-pie -no-pie -fsanitize=address,undefined \
    -I"$root/src" -I"$ort/include" -I"$fft" "${obs_includes[@]}" \
    "$root/tests/verify-experimental-engine-contracts.cpp" \
    -L"$ort/lib" -Wl,-rpath,"$ort/lib" -lonnxruntime "${obs_libs[@]}" -pthread \
    -o "$scratch/verify"
ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 "$scratch/verify" "$scratch/fixtures"

ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 "$scratch/verify" "$scratch/fixtures" fallback-only
