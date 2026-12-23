#!/usr/bin/env bash
set -euo pipefail
[[ $# == 2 ]] || { echo "usage: $0 build reader-model-directory" >&2; exit 2; }
build="$(realpath "$1")"
assets="$(realpath "$2")"
root="$(cd "$(dirname "$0")/.." && pwd)"
stage="$(mktemp -d)"
pid=
cleanup(){ if [[ -n "$pid" ]]; then kill "$pid" 2>/dev/null || true; wait "$pid" 2>/dev/null || true; fi; rm -rf -- "$stage"; }
trap cleanup EXIT
cmake --install "$build" --prefix "$stage/package" > "$stage/install.log"
pack="$stage/package/data/reader-runtime"
test -x "$pack/run-reader" || { echo "SOUND_READER_PACK_MISSING=1"; exit 1; }
test -s "$pack/python/lib/python3.12/LICENSE.txt"
cmp "$root/tools/reader-runtime/requirements.lock" "$pack/requirements.lock"
if find "$pack" -type f \( -name '*.onnx' -o -name '*.gguf' -o -name '*.safetensors' \) -print -quit | grep -q .; then
    echo "Unexpected bundled model"; exit 1
fi
mkdir -p "$stage/home" "$stage/config" "$stage/cache" "$stage/runtime"
chmod 700 "$stage/runtime"
export HOME="$stage/home" XDG_CONFIG_HOME="$stage/config" XDG_CACHE_HOME="$stage/cache" XDG_RUNTIME_DIR="$stage/runtime"
unset LD_LIBRARY_PATH PYTHONPATH PYTHONHOME PHONEMIZER_ESPEAK_LIBRARY
if [[ "${SOUND_TEST_MANAGED_READER:-0}" == 1 ]]; then
    export SOUND_TEST_MANAGED_READER_ASSETS="$assets"
else
mkdir -m700 "$XDG_RUNTIME_DIR/lll-sound-tts"
socket="$XDG_RUNTIME_DIR/lll-sound-tts/speech.sock"
"$pack/python/bin/python3.12" -I -B -c 'import sys, pathlib, kokoro_onnx, piper, onnxruntime; root=pathlib.Path(sys.argv[1]).resolve(); assert pathlib.Path(sys.prefix).resolve()==root; assert all(pathlib.Path(m.__file__).resolve().is_relative_to(root) for m in (kokoro_onnx,piper,onnxruntime)); assert "CPUExecutionProvider" in onnxruntime.get_available_providers(); print("SOUND_READER_RELOCATED=1")' "$pack/python"
"$pack/run-reader" --assets "$assets" --socket "$socket" > "$stage/worker.log" 2>&1 &
pid=$!
for i in $(seq 1 100); do
    if curl -fsS --unix-socket "$socket" http://localhost/healthz >/dev/null 2>&1; then break; fi
    if ! kill -0 "$pid" 2>/dev/null; then cat "$stage/worker.log"; exit 1; fi
    sleep .1
done
curl -fsS --unix-socket "$socket" http://localhost/healthz
fi
inc="$(pkg-config --variable=includedir libobs)/obs"
c++ -std=gnu++17 -O2 -pthread -I"$inc" -I"$root/src" "$root/tests/verify-tts-obs.cpp" $(pkg-config --libs libobs) -o "$stage/tts"
entries=('kokoro af_heart' 'piper en_US-amy-low')
if [[ "${SOUND_TEST_MANAGED_SANOTTS:-0}" == 1 ]]; then
    test "${SOUND_TEST_MANAGED_READER:-0}" == 1
    test -s "$pack/worker/libsound-sanotts-tiny.so"
    test -s "$stage/package/data/licenses/sanotts/LICENSE.MIT"
    "$pack/python/bin/python3.12" -I -B "$root/tests/verify-sanotts-reader.py" "$pack/worker" "$assets"
    entries=('sanotts en-hfc-26k' 'sanotts heart-nano' 'sanotts hfc-nano' 'sanotts heart')
fi
if [[ "${SOUND_TEST_MANAGED_SOPRANO:-0}" == 1 ]]; then
    test -x "$pack/codec-cpu/bin/tts-server" || { echo SOUND_SOPRANO_PACK_MISSING=1; exit 1; }
    test -s "$pack/codec-cpu/LICENSE"
    env -u LD_LIBRARY_PATH ldd "$pack/codec-cpu/bin/tts-server" > "$stage/codec-links"
    ! grep -q 'not found' "$stage/codec-links"
    grep -F "libggml.so.0 => $pack/codec-cpu/bin/../lib/libggml.so.0" "$stage/codec-links"
    entries=('codec_cpp default')
fi
if [[ "${SOUND_TEST_MANAGED_NATIVE_SPEECH:-0}" == 1 ]]; then
    test -s "$pack/native-turbo/libaudiocpp.so.0.1.0" || { echo SOUND_NATIVE_TURBO_PACK_MISSING=1; exit 1; }
    test -s "$pack/native-kokoro/libaudiocpp.so.0.1.0" || { echo SOUND_NATIVE_KOKORO_PACK_MISSING=1; exit 1; }
    for kind in native-turbo native-kokoro; do
        test -s "$pack/$kind/notices/LICENSE-audiocpp.txt"
        test -s "$pack/$kind/notices/LICENSE-ggml.txt"
        LD_LIBRARY_PATH="$pack/$kind" ldd "$pack/$kind/libaudiocpp.so.0.1.0" > "$stage/$kind-links"
        ! grep -q 'not found' "$stage/$kind-links"
    done
    ! grep -E 'libcuda|libcublas|libcudart' "$stage/native-turbo-links"
    for name in libcublas.so.12 libcublasLt.so.12 libcudart.so.12; do
        grep -F "$name => $pack/native-kokoro/$name " "$stage/native-kokoro-links"
    done
    test ! -e "$pack/native-kokoro/libcuda.so.1"
    test -s "$pack/native-kokoro/notices/EULA-cuda.txt"
    entries=('kokoro_native af_heart' 'chatterbox_native default')
fi
if [[ "${SOUND_TEST_MANAGED_ZONOS:-0}" == 1 ]]; then
    test -x "$pack/zonos-native/zonos3-server" || { echo SOUND_ZONOS_PACK_MISSING=1; exit 1; }
    for name in LICENSE-ggml LICENSE-textnorm LICENSE-zonos3 SOURCE-PINS.json; do
        test -s "$pack/zonos-native/$name"
    done
    test -s "$pack/zonos-native/notices/EULA-cuda.txt"
    test ! -e "$pack/zonos-native/libcuda.so.1"
    for binary in zonos3-server libggml-cuda.so.0; do
        LD_LIBRARY_PATH="$pack/zonos-native" ldd "$pack/zonos-native/$binary" > "$stage/zonos-$binary-links"
        ! grep -q 'not found' "$stage/zonos-$binary-links"
    done
    for name in libcublas.so.12 libcublasLt.so.12 libcudart.so.12; do
        grep -F "$name => $pack/zonos-native/$name " "$stage/zonos-libggml-cuda.so.0-links"
    done
    entries=('zonos3 Savannah_en-American_F_1')
fi
if [[ "${SOUND_TEST_MANAGED_BARK:-0}" == 1 ]]; then
    test -x "$pack/bark-native/sound-bark" || { echo SOUND_BARK_PACK_MISSING=1; exit 1; }
    test -x "$pack/run-bark"
    for name in LICENSE-BARK LICENSE-GGML LICENSE-SUNO NOTICE-ENCODEC notices/EULA-cuda.txt; do
        test -s "$pack/bark-native/$name"
    done
    test ! -e "$pack/bark-native/libcuda.so.1"
    test ! -e "$pack/bark-native/bark-small-q4_0.bin"
    LD_LIBRARY_PATH="$pack/bark-native" ldd "$pack/bark-native/sound-bark" > "$stage/bark-links"
    ! grep -q 'not found' "$stage/bark-links"
    for name in libcublas.so.12 libcublasLt.so.12 libcudart.so.12; do
        grep -F "$name => $pack/bark-native/$name " "$stage/bark-links"
    done
    entries=('bark default')
fi
for entry in "${entries[@]}"; do
    read -r engine voice <<< "$entry"
    if ! xvfb-run -a timeout 180 "$stage/tts" "$stage/package/bin/64bit/live-latent-lab-sound.so" "$stage/package/data" "$engine" "$voice" >"$stage/$engine.log" 2>&1; then
        tail -50 "$stage/$engine.log"; if [[ -n "$pid" ]]; then tail -40 "$stage/worker.log"; fi; exit 1
    fi
    grep -E 'SOUND_TTS_REAL_OBS .*pass=1' "$stage/$engine.log"
    if [[ "${SOUND_TEST_MANAGED_READER:-0}" == 1 ]]; then
        grep -E 'SOUND_MANAGED_READER_SHARED .*pass=1' "$stage/$engine.log"
        grep -F 'SOUND_MANAGED_READER_REAPED pass=1' "$stage/$engine.log"
        if [[ "$engine" == bark ]]; then
            grep -E 'SOUND_MANAGED_BARK_ROUTE_SWITCH .*pass=1' "$stage/$engine.log"
            [[ "$(grep -c 'SOUND_MANAGED_READER_READY pid=' "$stage/$engine.log")" == 2 ]]
        else
        [[ "$(grep -c 'SOUND_MANAGED_READER_READY pid=' "$stage/$engine.log")" == 1 ]]
        fi
    fi
done
if [[ -n "$pid" ]]; then grep -E 'SOUND_TTS_PROVIDER model=(kokoro|piper)' "$stage/worker.log"; fi
if [[ "${SOUND_TEST_MANAGED_BARK:-0}" == 1 ]]; then
    SOUND_TEST_PACKAGED_BARK="$pack/run-bark" SOUND_TEST_PACKAGED_BARK_ASSETS="$assets" \
        "$pack/python/bin/python3.12" -I -B "$root/tests/verify-bark-cancel.py" \
        "$pack/bark-native/sound-bark" "$assets/bark/bark-small-q4_0.bin" cuda-hybrid
fi
if [[ "${SOUND_TEST_MANAGED_SANOTTS:-0}" == 1 ]]; then
    xvfb-run -a timeout 120 "$stage/tts" "$stage/package/bin/64bit/live-latent-lab-sound.so" "$stage/package/data" sanotts_delegate en-hfc-26k >"$stage/sanotts-delegate.log" 2>&1 || { tail -80 "$stage/sanotts-delegate.log"; exit 1; }
    grep -F 'SOUND_SANOTTS_WORKER_RECOVERY pass=1' "$stage/sanotts-delegate.log"
    grep -F 'SOUND_LOCAL_DELEGATE_PASS=1' "$stage/sanotts-delegate.log"
fi
echo 'SOUND_STAGED_READER_RUNTIME pass=1'
