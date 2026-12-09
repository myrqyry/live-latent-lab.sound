#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
: "${SOUND_RAVE_WORKER:?Path to built CUDA worker}"
: "${SOUND_RAVE_MODEL:?Path to explicitly licensed local model directory}"
: "${SOUND_RAVE_FIXTURE:?Path to permitted audio fixture, at least 4 seconds}"
: "${SOUND_RAVE_TEST_DIR:?Choose scratch directory on a drive with adequate space}"
: "${XDG_RUNTIME_DIR:?Private runtime directory required}"
mkdir -p "$SOUND_RAVE_TEST_DIR"
work="$(mktemp -d "$SOUND_RAVE_TEST_DIR/rave-XXXXXX")"
sockdir="$(mktemp -d "$XDG_RUNTIME_DIR/rave-test-XXXXXX")"
chmod 700 "$sockdir"
pid=''
cleanup(){
 if [[ -n "$pid" ]]; then kill "$pid" 2>/dev/null || true; wait "$pid" 2>/dev/null || true; fi
 rm -f "$sockdir/worker.sock"; rmdir "$sockdir"
 echo "RAVE test evidence: $work"
}
trap cleanup EXIT
export XDG_CACHE_HOME="$work/cache"
cxx="${CXX:-c++}"
inc="$(pkg-config --variable=includedir libobs)/obs"
"$cxx" -std=c++17 -O2 -pthread -I"$root/src" "$root/tests/verify-rave-pipeline.cpp" -o "$work/pipeline"
"$work/pipeline"
"$cxx" -std=c++17 -O2 -I"$root/src" "$root/tests/verify-rave-protocol.cpp" -o "$work/protocol"
"$work/protocol"
cmake -S "$root" -B "$work/build" -G Ninja -DSOUND_EFFECTS=rave -DSOUND_EXPERIMENTAL=ON -DCMAKE_BUILD_TYPE=Release -DOBS_PLUGIN_DESTINATION=bin/64bit -DOBS_DATA_DESTINATION=data
cmake --build "$work/build" -j4
cmake --install "$work/build" --prefix "$work/stage"
module="$work/stage/bin/64bit/live-latent-lab-sound.so"
"$cxx" -std=gnu++17 -O2 -I"$inc" "$root/tests/verify-module-load.cpp" -Wl,--no-as-needed -lobs-frontend-api $(pkg-config --libs libobs) -Wl,--as-needed -o "$work/registry"
QT_QPA_PLATFORM=offscreen xvfb-run -a timeout 20 "$work/registry" "$module" "$work/stage/data" rave >"$work/registry.log" 2>&1
grep -F 'SOUND_REGISTRY_MATCH=1 EXPECTED=[rave] ACTUAL_COUNT=1' "$work/registry.log"
"$cxx" -std=gnu++17 -O2 -pthread -I"$inc" "$root/tests/verify-rave-obs.cpp" $(pkg-config --libs libobs) -o "$work/obs-test"
"$SOUND_RAVE_WORKER" "$SOUND_RAVE_MODEL" "$sockdir/worker.sock" >"$work/worker.log" 2>&1 & pid=$!
for ((i=0;i<150;i++)); do
 [[ -S "$sockdir/worker.sock" ]] && break
 kill -0 "$pid" || { cat "$work/worker.log"; exit 1; }
 sleep .1
done
test -S "$sockdir/worker.sock"
for rate in 48000 44100; do
ffmpeg -nostdin -v error -i "$SOUND_RAVE_FIXTURE" -t 4 -ar "$rate" -ac 1 -f f32le "$work/input-$rate.raw"
test "$(stat -c %s "$work/input-$rate.raw")" = "$((rate*4*4))"
for spec in 'missing 0' 'dry 0' 'wet 0' 'edit 1.5' 'wide 0'; do
 read -r mode latent <<< "$spec"
 sock="$sockdir/worker.sock"; [[ "$mode" != missing ]] || sock="$sockdir/missing.sock"
 QT_QPA_PLATFORM=offscreen xvfb-run -a timeout 15 "$work/obs-test" "$module" "$work/stage/data" "$work/input-$rate.raw" "$sock" "$mode" "$latent" "$rate" >"$work/$rate-$mode.log" 2>&1 || { tail -40 "$work/$rate-$mode.log"; exit 1; }
 grep 'RAVE_OBS' "$work/$rate-$mode.log"
done
python3 - "$work" "$rate" <<'PY'
import array,sys
from pathlib import Path
def load(mode):
    a=array.array('f')
    a.frombytes((Path(sys.argv[1])/('input-'+sys.argv[2]+'.raw.'+mode+'.out')).read_bytes())
    return a
a,b=load('wet'),load('edit')
assert len(a)==len(b)==int(sys.argv[2])*8
mae=sum(abs(x-y) for x,y in zip(a,b))/len(a)
assert mae>.001
print('REAL_OBS_LATENT_EDIT_MAE',sys.argv[2],mae)
PY
done
grep 'RAVE_WORKER_READY CUDA' "$work/worker.log"
kill "$pid"; wait "$pid"; pid=''
test ! -e "$sockdir/worker.sock"
echo 'SOUND_RAVE_REAL_OBS_PASS=1'
