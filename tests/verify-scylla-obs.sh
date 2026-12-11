#!/usr/bin/env bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
module="$(realpath "$1")"
python="$(realpath -s "$2")"
source="$(realpath "$3")"
library="$(realpath "$4")"
scylla="$(realpath "$5")"
work="$(mktemp -d /tmp/sound-scylla-obs.XXXXXX)"
generation=v2
worker_dir=lll-sound-scylla
if [[ "${SOUND_SCYLLA_TEST_V4:-}" == 1 ]]; then generation=v4;worker_dir=lll-sound-scylla-v4;fi
pid=""
cleanup(){ if [[ -n "$pid" ]]; then kill "$pid" 2>/dev/null || true; wait "$pid" 2>/dev/null || true; fi; rm -rf "$work"; }
trap cleanup EXIT
mkdir -m700 "$work/$worker_dir" "$work/designs"
export XDG_RUNTIME_DIR="$work"
export PYTHONPATH="$scylla"
if [[ -n "${SOUND_SCYLLA_PACKAGE:-}" ]]; then
    export PYTHONPATH="$SOUND_SCYLLA_PACKAGE/scylla-$generation/site:$scylla"
fi
"$python" -s -B - "$work/designs" <<'PY'
from pathlib import Path
import sys
from scyllasband.voice_blend import Mixture
from scyllasband.voice_studio import DesignBook
from scyllasband.voice_style import VoiceStyle, save_style
p=Path(sys.argv[1])
DesignBook([Mixture("trio",("scylla","gwen","poppy"),(.2,.3,.5),vocoder=(0,1,0))]).save(p/"voices.json")
save_style(VoiceStyle(pitch=2,air=2),p/"style.json")
(p/"duplicate.json").write_text('{"schema":3,"blends":[{"name":"trio"},{"name":"trio"}]}')
(p/"invalid.json").write_text('{"schema":3,"blends":[{"name":"../unsafe"}]}')
(p/"oversized.json").write_text(" "*65537)
(p/"symlink.json").symlink_to(p/"voices.json")

PY
if [[ "${SOUND_TEST_MANAGED_SCYLLA:-0}" == 1 ]]; then
    mkdir -p "$work/assets/scylla"
    ln -s "$source" "$work/assets/scylla/$generation"
    export SOUND_TEST_MANAGED_READER_ASSETS="$work/assets"
    export SOUND_TEST_SCYLLA_DESIGNS="$work/designs" SOUND_TEST_SCYLLA_SCRATCH="${SOUND_SCYLLA_PREVIEW_ROOT:-$work}"
elif [[ -n "${SOUND_SCYLLA_PACKAGE:-}" ]]; then
    "$SOUND_SCYLLA_PACKAGE/run-scylla" "$generation" --bundle "$source" --design-dir "$work/designs" --preview-root "${SOUND_SCYLLA_PREVIEW_ROOT:-$work}" --socket "$work/$worker_dir/speech.sock" >"$work/worker.log" 2>&1 & pid=$!
else
    "$python" "$repo/tools/scylla_tts_worker.py" --bundle "$source" --library "$library" --design-dir "$work/designs" --generation "$generation" --preview-root "${SOUND_SCYLLA_PREVIEW_ROOT:-$work}" --socket "$work/$worker_dir/speech.sock" >"$work/worker.log" 2>&1 & pid=$!
fi
if [[ -n "$pid" ]]; then
for i in $(seq 1 100);do [[ -S "$work/$worker_dir/speech.sock" ]]&&break;kill -0 "$pid";sleep .1;done
test -S "$work/$worker_dir/speech.sock"
fi
inc="$(pkg-config --variable=includedir libobs)/obs"
"${CXX:-c++}" -std=gnu++17 -O2 -pthread -I"$inc" "$repo/tests/verify-tts-obs.cpp" $(pkg-config --libs libobs) -o "$work/probe"
data="$repo/data"
if [[ -n "${SOUND_SCYLLA_PACKAGE:-}" ]]; then data="${SOUND_SCYLLA_PACKAGE%/reader-runtime}"; fi
QT_QPA_PLATFORM=offscreen xvfb-run -a timeout 150 "$work/probe" "$module" "$data" scylla scylla >"$work/obs.log" 2>&1 || { cat "$work/obs.log"; if [[ -n "$pid" ]]; then cat "$work/worker.log"; fi;exit 1; }
grep 'SOUND_SCYLLA_CATALOG=1 bounded=1' "$work/obs.log"
grep 'SOUND_SCYLLA_OBS picker=1 blend=1 recipe=1 cancel_recover=1 trio=1 quartet=1' "$work/obs.log"
grep -E 'SOUND_TTS_REAL_OBS backend=scylla.*pass=1' "$work/obs.log"
if [[ -n "$pid" ]]; then
    grep SOUND_SCYLLA_WORKER_READY "$work/worker.log"
else
    grep -E 'SOUND_MANAGED_READER_SHARED .*pass=1' "$work/obs.log"
    grep -F 'SOUND_MANAGED_READER_REAPED pass=1' "$work/obs.log"
    [[ "$(grep -c 'SOUND_MANAGED_READER_READY pid=' "$work/obs.log")" == 1 ]]
fi
