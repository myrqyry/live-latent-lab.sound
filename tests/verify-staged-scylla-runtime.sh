#!/usr/bin/env bash
set -euo pipefail
[[ $# == 4 ]] || { echo "usage: $0 build generation model-bundle scratch-parent" >&2; exit 2; }
build="$(realpath "$1")"; gen="$2"; bundle="$(realpath "$3")"
[[ "$gen" == v2 || "$gen" == v4 ]]
root="$(cd "$(dirname "$0")/.." && pwd)"
stage="$(mktemp -d "$4/scylla-stage.XXXXXX")"
trap 'rm -rf -- "$stage"' EXIT
cmake --install "$build" --prefix "$stage/package" >"$stage/install.log"
pack="$stage/package/data/reader-runtime"
test -x "$pack/run-scylla" || { echo SOUND_SCYLLA_PACK_MISSING=1; exit 1; }
test -s "$pack/scylla-$gen/native/libscyllasband.so"
test -s "$pack/scylla-$gen/source/LICENSE"
test -s "$pack/scylla-$gen/site/ai_edge_litert/libLiteRt.so"
if find "$pack/scylla-$gen" -type f \( -iname '*.tflite' -o -iname '*.onnx' -o -iname '*.safetensors' \) -print -quit | grep -q .; then exit 1; fi
LD_LIBRARY_PATH="$pack/scylla-$gen/site/ai_edge_litert" ldd "$pack/scylla-$gen/native/libscyllasband.so" > "$stage/links"
grep -F "libLiteRt.so => $pack/scylla-$gen/site/ai_edge_litert/libLiteRt.so" "$stage/links"
! grep -q 'not found' "$stage/links"
mkdir -p "$stage/home" "$stage/cache" "$stage/config"
export HOME="$stage/home" XDG_CACHE_HOME="$stage/cache" XDG_CONFIG_HOME="$stage/config"
unset PYTHONPATH PYTHONHOME LD_LIBRARY_PATH
export SOUND_SCYLLA_PACKAGE="$pack" SOUND_SCYLLA_PREVIEW_ROOT="$stage"
if [[ "$gen" == v4 ]]; then export SOUND_SCYLLA_TEST_V4=1; else unset SOUND_SCYLLA_TEST_V4; fi
bash "$root/tests/verify-scylla-obs.sh" "$stage/package/bin/64bit/live-latent-lab-sound.so" "$pack/python/bin/python3.12" "$bundle" "$pack/scylla-$gen/native/libscyllasband.so" "$pack/scylla-$gen/source"
echo "SOUND_STAGED_SCYLLA generation=$gen pass=1"
