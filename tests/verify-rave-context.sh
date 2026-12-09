#!/usr/bin/env bash
# This is a qualification gate, not a production installer.
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
: "${SOUND_RAVE_WORKER:?Context-capable CUDA worker}"
: "${SOUND_RAVE_REFERENCE:?Built verify-rave-context-reference executable}"
: "${SOUND_RAVE_MODEL:?Exact qualified magnets_z8 package}"
: "${SOUND_RAVE_FIXTURE:?Permitted fixture at least four seconds}"
: "${SOUND_RAVE_TEST_DIR:?Scratch directory on a drive with adequate space}"
: "${XDG_RUNTIME_DIR:?Private runtime directory required}"
mkdir -p "$SOUND_RAVE_TEST_DIR"
work="$(mktemp -d "$SOUND_RAVE_TEST_DIR/context-XXXXXX")"
trap 'echo "Context evidence: $work"' EXIT
export XDG_CACHE_HOME="$work/cache"
cxx="${CXX:-c++}"
inc="$(pkg-config --variable=includedir libobs)/obs"
"$cxx" -std=c++17 -O2 -I"$root/src" "$root/tests/verify-rave-context-pipeline.cpp" -o "$work/pipeline"
"$work/pipeline"
cmake -S "$root" -B "$work/build" -G Ninja -DSOUND_EFFECTS=rave -DSOUND_EXPERIMENTAL=ON -DSOUND_RAVE_CONTEXT=ON -DCMAKE_BUILD_TYPE=Release -DOBS_PLUGIN_DESTINATION=bin/64bit -DOBS_DATA_DESTINATION=data
cmake --build "$work/build" -j4
cmake --install "$work/build" --prefix "$work/stage"
module="$work/stage/bin/64bit/live-latent-lab-sound.so"
"$cxx" -std=gnu++17 -O2 -pthread -I"$inc" "$root/tests/verify-rave-obs.cpp" $(pkg-config --libs libobs) -o "$work/obs-test"
ffmpeg -nostdin -v error -i "$SOUND_RAVE_FIXTURE" -t 4 -ar 48000 -ac 1 -f f32le "$work/input.raw"
test "$(stat -c %s "$work/input.raw")" = 768000
for spec in 'context-dry 0' 'context 0' 'context-edit 1.5' 'context-lfo 0'; do
 read -r mode latent <<< "$spec"
 QT_QPA_PLATFORM=offscreen xvfb-run -a timeout 30 "$work/obs-test" "$module" "$work/stage/data" "$work/input.raw" "$XDG_RUNTIME_DIR/unused-rave-context.sock" "$mode" "$latent" 48000 "$SOUND_RAVE_WORKER" "$SOUND_RAVE_MODEL" >"$work/$mode.log" 2>&1 || { tail -45 "$work/$mode.log"; exit 1; }
 grep 'RAVE_OBS' "$work/$mode.log"
done
python3 - "$work" <<'PY'
import array,sys
from pathlib import Path
p=Path(sys.argv[1])
def read(mode):
 a=array.array('f');a.frombytes((p/('input.raw.'+mode+'.out')).read_bytes());return a
base=read('context')
for mode in ['context-edit','context-lfo']:
 v=read(mode);assert len(base)==len(v)==384000
 mae=sum(abs(x-y) for x,y in zip(base,v))/len(base)
 assert mae>.001
 print('CONTEXT_REAL_AUDIO',mode,mae)
PY
# Preserve the original strict full-clip parity thresholds. Report both
# comparisons, even if the first fails. Zero transport error is not
# whole-clip parity.
failed=0
for spec in 'context 0' 'context-edit 1.5'; do
 read -r mode latent <<< "$spec"
 "$SOUND_RAVE_REFERENCE" "$SOUND_RAVE_MODEL" "$work/input.raw" "$work/input.raw.$mode.out" "$latent" | tee "$work/$mode-reference.log" || failed=1
done
if [[ "$failed" != 0 ]]; then echo 'RAVE_CONTEXT_STRICT_PARITY_FAILED';exit 1;fi
echo 'RAVE_CONTEXT_STRICT_PARITY_PASS'
