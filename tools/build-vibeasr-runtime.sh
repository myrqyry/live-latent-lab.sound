#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
if [[ $# != 2 ]]; then echo 'Usage: build-vibeasr-runtime.sh PINNED_UPSTREAM_CHECKOUT NEW_OUTPUT_DIR' >&2; exit 2; fi
src=$(realpath "$1"); out=$(realpath -m "$2"); here=$(cd "$(dirname "$0")" && pwd)
[[ ! -e "$out" ]] || { echo 'Output already exists; preserve the existing runtime' >&2; exit 2; }
python3 "$here/patch-vibeasr-worker.py" "$src"
[[ $(git -C "$src/3rdparty/llama.cpp" rev-parse HEAD) == a2fdadc20285df2dce90402fca9264a93a8eb32f ]] || { echo 'Wrong llama.cpp submodule revision' >&2; exit 2; }
cmake -S "$src" -B "$src/build" -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF -DLLAMA_BUILD_TESTS=OFF -DLLAMA_BUILD_EXAMPLES=OFF
cmake --build "$src/build" --target asr_stream_server -j "${SOUND_BUILD_JOBS:-2}"
mkdir -p "$out"
install -m 0755 "$src/build/bin/asr_stream_server" "$out/sound-vibeasr-worker"
install -m 0644 "$src/LICENSE" "$out/VIBEASR-LICENSE"
install -m 0644 "$src/3rdparty/llama.cpp/LICENSE" "$out/VIBEASR-LLAMA-LICENSE"
{
  printf '%s\n' 'VibeASR.cpp: https://github.com/microsoft/VibeASR.cpp' 'Pinned source: c4334009c88060f86cdbbd684b62662f710b6c20' 'llama.cpp submodule: a2fdadc20285df2dce90402fca9264a93a8eb32f' 'Sound IPC patch: tools/patch-vibeasr-worker.py' 'No model weights included. Review upstream third-party notices before redistribution.'
} > "$out/VIBEASR-PROVENANCE.txt"
(cd "$out"; sha256sum sound-vibeasr-worker VIBEASR-LICENSE VIBEASR-LLAMA-LICENSE VIBEASR-PROVENANCE.txt > VIBEASR-SHA256SUMS; sha256sum -c VIBEASR-SHA256SUMS)
