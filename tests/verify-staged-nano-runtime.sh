#!/usr/bin/env bash
set -euo pipefail
[[ $# == 3 ]] || { echo "usage: $0 build model-root scratch-parent" >&2; exit 2; }
build="$(realpath "$1")"; model="$(realpath "$2")"; root="$(cd "$(dirname "$0")/.." && pwd)"
stage="$(mktemp -d "$3/nano-stage.XXXXXX")"
trap 'rm -rf -- "$stage"' EXIT
cmake --install "$build" --prefix "$stage/package" >"$stage/install.log"
pack="$stage/package/data/nano-runtime"
test -x "$pack/run-nano" || { echo SOUND_NANO_PACK_MISSING=1; exit 1; }
cmp "$root/tools/nano-runtime/requirements.lock" "$pack/requirements.lock"
for license in python/lib/python3.11/LICENSE.txt source/chatterbox/LICENSE source/perth/LICENSE; do test -s "$pack/$license"; done
test -s "$pack/source/perth/src/perth/perth_net/pretrained/implicit/perth_net_250000.pth.tar"
test ! -e "$pack/python/lib/python3.11/site-packages/gradio"
test ! -e "$pack/python/lib/python3.11/site-packages/pre_commit"
env -u LD_LIBRARY_PATH ldd "$pack/python/lib/python3.11/site-packages/torch/lib/libtorch_cuda.so" > "$stage/torch-links"
! grep -q 'not found' "$stage/torch-links"
grep -E 'libcudart.so.12 => .*nano-runtime/python/.*nvidia/cuda_runtime/lib/libcudart.so.12' "$stage/torch-links"

if find "$pack" -type f \( -name 't3_nano_v1.safetensors' -o -name 'conds.pt' -o -name 's3gen_meanflow.safetensors' -o -name 've.safetensors' \) -print -quit | grep -q .; then exit 1; fi
mkdir -p "$stage/home" "$stage/cache" "$stage/config" "$stage/assets"
# User-owned checkpoint stays outside the staged installation.
ln -s "$model" "$stage/assets/chatterbox-nano"
# Windows staging filesystems may not support Unix sockets.
runtime="$(mktemp -d /tmp/sound-nano-runtime.XXXXXX)"
cleanup(){
    rm -rf -- "$runtime"
    if [[ "${SOUND_TEST_KEEP_NANO_STAGE:-0}" == 1 ]]; then
        echo "SOUND_NANO_STAGE=$stage"
    else
        rm -rf -- "$stage"
    fi
}
trap cleanup EXIT
chmod 700 "$runtime"
export HOME="$stage/home" XDG_CACHE_HOME="$stage/cache" XDG_CONFIG_HOME="$stage/config" XDG_RUNTIME_DIR="$runtime"
export SOUND_TEST_MANAGED_READER_ASSETS="$stage/assets"
unset PYTHONPATH PYTHONHOME LD_LIBRARY_PATH
mkdir "$stage/missing"
if "$pack/run-nano" --assets "$stage/missing" --socket "$runtime/invalid.sock" --parent-pid "$$"; then
    echo 'Incomplete Nano assets were accepted'; exit 1
fi
test ! -e "$runtime/invalid.sock"
# Check the actual isolated worker imports before entering the OBS test.
"$pack/python/bin/python3.11" -I -B -c 'import sys;sys.path.insert(0,sys.argv[1]);import tts_worker; assert tts_worker.Engine("chatterbox",None).supports("chatterbox")' "$pack/worker"


"$pack/python/bin/python3.11" -I -B -c 'import sys,pathlib,torch; p=pathlib.Path(sys.argv[1]).resolve(); assert pathlib.Path(torch.__file__).resolve().is_relative_to(p); assert torch.__version__=="2.6.0+cu124" and torch.cuda.is_available(); print("SOUND_NANO_STAGED_CUDA=1")' "$pack"
inc="$(pkg-config --variable=includedir libobs)/obs"
c++ -std=gnu++17 -O2 -pthread -I"$inc" -I"$root/src" "$root/tests/verify-tts-obs.cpp" $(pkg-config --libs libobs) -o "$stage/probe"
if ! xvfb-run -a timeout 300 "$stage/probe" "$stage/package/bin/64bit/live-latent-lab-sound.so" "$stage/package/data" chatterbox default >"$stage/obs.log" 2>&1; then tail -70 "$stage/obs.log";exit 1;fi
grep -E 'SOUND_TTS_REAL_OBS backend=chatterbox .*pass=1' "$stage/obs.log"
grep -E 'SOUND_MANAGED_READER_SHARED .*pass=1' "$stage/obs.log"
grep -F 'SOUND_MANAGED_READER_REAPED pass=1' "$stage/obs.log"
[[ "$(grep -c 'SOUND_MANAGED_READER_READY pid=' "$stage/obs.log")" == 1 ]]
echo SOUND_STAGED_NANO_RUNTIME_PASS=1
