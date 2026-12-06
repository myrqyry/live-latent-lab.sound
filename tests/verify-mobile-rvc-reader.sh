#!/usr/bin/env bash
# Isolated Linux qualification; never links into OBS. Torch only creates a test fixture.
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
u="$repo/third_party/mobile-rvc-reader"
: "${RVC_READER_BUILD:?choose a new scratch directory}"
mkdir "$RVC_READER_BUILD"
b="$RVC_READER_BUILD"
"${RVC_READER_PYTHON:-python3}" - "$b" <<'PY'
import sys,torch
from pathlib import Path
torch.save(dict(version='v2',f0=1,config=[1,2],weight={'example':torch.arange(6,dtype=torch.float32).reshape(2,3)}),Path(sys.argv[1])/'valid.pth')
PY
flags=(-std=c++17 -O1 -g -Wall -Wextra -Werror -I"$u")
if [[ "${RVC_READER_SANITIZE:-0}" == 1 ]]; then
 flags+=(-fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie)
fi
"${CXX:-c++}" "${flags[@]}" "$repo/tests/verify-mobile-rvc-reader-bounds.cpp" "$u/pth_reader.cpp" -o "$b/bounds"
"${CXX:-c++}" "${flags[@]}" "$repo/tests/probe-mobile-rvc-checkpoint.cpp" "$u/pth_reader.cpp" -lcrypto -o "$b/probe"
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 "$b/bounds" "$b/valid.pth"
python3 "$repo/tests/verify-mobile-rvc-malformed.py" --probe "$b/probe" --fixture "$b/valid.pth"
PYTHONDONTWRITEBYTECODE=1 python3 "$repo/tests/verify-mobile-rvc-probe-parser.py"
