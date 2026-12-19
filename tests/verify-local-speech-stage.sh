#!/usr/bin/env bash
# Stage one package, then exercise real local speech in disposable OBS profiles.
set -euo pipefail
if (( $# < 4 || $# > 5 )); then
    echo "usage: $0 build whisper-model piper-model-root speech-wav [new-output.tar.gz]" >&2
    exit 2
fi
root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
build=$(realpath "$1")
whisper=$(realpath "$2")
assets=$(realpath "$3")
wav=$(realpath "$4")
archive=
if (( $# == 5 )); then
    archive=$(realpath -m "$5")
    [[ "$archive" == *.tar.gz && ! -e "$archive" && ! -L "$archive" && -d "$(dirname "$archive")" ]] ||
        { echo "Choose a new .tar.gz path in an existing output directory." >&2; exit 2; }
fi
test -s "$whisper" && test -s "$wav"
test -s "$assets/piper/en_US-amy-low.onnx"
test -s "$assets/piper/en_US-amy-low.onnx.json"
stage=$(mktemp -d /tmp/sound-speech.XXXXXX)
output_tmp=
cleanup() {
    if [[ -n "$output_tmp" ]]; then rm -f -- "$output_tmp"; fi
    rm -rf -- "$stage"
}
trap cleanup EXIT
cmake --install "$build" --prefix "$stage/package" >"$stage/install.log"
package="$stage/package"
module="$package/bin/64bit/live-latent-lab-sound.so"
data="$package/data"
pack="$data/reader-runtime"
runtime="$package/bin/64bit/stt-runtime"
test -s "$module"
test -s "$data/LICENSE" && test -s "$data/NOTICE.md"
test -x "$pack/run-reader"
cmp "$root/tools/reader-runtime/requirements.lock" "$pack/requirements.lock"
for lib in libwhisper.so.1 libggml.so.0 libggml-base.so.0 libggml-cpu.so.0; do
    test -s "$runtime/$lib"
    env -u LD_LIBRARY_PATH ldd "$runtime/$lib" >"$stage/links"
    ! grep -q 'not found' "$stage/links"
    if grep -E 'lib(ggml|whisper).* => ' "$stage/links" | grep -vF "$runtime/"; then exit 1; fi
done
if find "$package" -type f \( -iname '*.onnx' -o -iname '*.gguf' -o -iname '*.safetensors' -o -name 'ggml-*.bin' \) -print -quit | grep -q .; then
    echo "Unexpected bundled model in local speech candidate."; exit 1
fi
# Only the explicit Piper model directory is visible to the voice tests;
# the parent is disposable so the recovery receipt never enters user assets.
mkdir -p "$stage/assets"
ln -s "$assets/piper" "$stage/assets/piper"
export SOUND_TEST_MANAGED_READER_ASSETS="$stage/assets" SOUND_TEST_PACKAGED_PIPER=1
unset LD_LIBRARY_PATH PYTHONPATH PYTHONHOME PHONEMIZER_ESPEAK_LIBRARY
export LIBGL_ALWAYS_SOFTWARE=1 HF_HUB_OFFLINE=1 TRANSFORMERS_OFFLINE=1
inc="$(pkg-config --variable=includedir libobs)/obs"
cxx=${CXX:-c++}
"$cxx" -std=gnu++17 -O2 -pthread -I"$inc" "$root/tests/verify-stt-obs.cpp" $(pkg-config --libs libobs) -o "$stage/stt"
"$cxx" -std=gnu++17 -O2 -pthread -I"$inc" -I"$root/src" "$root/tests/verify-tts-obs.cpp" $(pkg-config --libs libobs) -o "$stage/tts"
"$cxx" -std=gnu++17 -O2 -fPIC -I"$inc" "$root/tests/verify-sound-settings-defaults.cpp" $(pkg-config --cflags --libs Qt6Widgets) $(pkg-config --libs libobs) -o "$stage/settings"
use_clean_profile() {
    local profile="$stage/profile-$1"
    mkdir -p "$profile/"{home,config,data,cache,runtime}
    chmod 700 "$profile/runtime"
    export HOME="$profile/home" XDG_CONFIG_HOME="$profile/config" XDG_DATA_HOME="$profile/data" XDG_CACHE_HOME="$profile/cache" XDG_RUNTIME_DIR="$profile/runtime"
}
probe() {
    local name=$1; shift
    use_clean_profile "$name"
    if ! xvfb-run -a timeout 120 "$@" >"$stage/$name.log" 2>&1; then
        tail -90 "$stage/$name.log"
        return 1
    fi
    grep -E '^SOUND_(SETTINGS|STT_INITIAL_READY|STT_REAL|STT_LIFECYCLE|LOCAL_SPEECH_FIRST_RUN|TTS_AUDITION|TTS_REAL_OBS|MANAGED_RECOVERY|MANAGED_READER_SHARED|MANAGED_READER_REAPED)' "$stage/$name.log" || true
}
"$cxx" -std=gnu++17 -O2 -I"$inc" "$root/tests/verify-module-load.cpp" -Wl,--no-as-needed -lobs-frontend-api $(pkg-config --libs libobs) -Wl,--as-needed -o "$stage/registry"
probe registry "$stage/registry" "$module" "$data" 'stem_live;yamnet;tts;stt'
grep -F "SOUND_REGISTRY_MATCH=1 " "$stage/registry.log"
probe shared-settings "$stage/settings" "$module" "$data"
probe settings "$stage/settings" "$module" "$data" --local-speech
if [[ -n "${SOUND_YAMNET_MODEL:-}" ]]; then
    test -s "$runtime/mediapipe/libmediapipe-1.2.3.so"
    yamnet=$(realpath "$SOUND_YAMNET_MODEL")
    "$cxx" -std=gnu++17 -O2 -pthread -I"$inc" "$root/tests/verify-yamnet-obs-audio.cpp" $(pkg-config --libs libobs) -o "$stage/classifier"
    # Blank per-filter path exercises actual packaged runtime discovery.
    for rate in 48000 44100; do
        SOUND_YAMNET_TEST_RATE="$rate" probe "classifier-$rate" "$stage/classifier" "$module" "$data" "" "$yamnet"
        grep -E '^SOUND_YAMNET_REAL_OBS_(DRY_STEREO|AUDIO_PASS)' "$stage/classifier-$rate.log"
    done
fi
for rate in 48000 44100; do
    ffmpeg -nostdin -v error -i "$wav" -ar "$rate" -ac 1 -f f32le "$stage/speech-$rate.raw"
    # No overrides, no installed sibling plugin or external worker.
    probe "whisper-$rate" "$stage/stt" "$module" "$data" "$whisper" "$stage/speech-$rate.raw" "$rate"
    grep -Eq '^SOUND_STT_REAL .*routed=1 dry=1 .*pass=1' "$stage/whisper-$rate.log"
done
SOUND_TTS_TEST_AUDITION=1 probe audition "$stage/tts" "$module" "$data" piper en_US-amy-low
grep -Fx 'SOUND_LOCAL_SPEECH_FIRST_RUN=1' "$stage/audition.log"
grep -Eq '^SOUND_TTS_AUDITION .*pass=1' "$stage/audition.log"
probe piper "$stage/tts" "$module" "$data" piper en_US-amy-low
grep -F 'SOUND_MANAGED_READER_REAPED pass=1' "$stage/piper.log"
# Fault injection adds a PID receipt only to a disposable copy. Run the exact
# production launcher with the packaged Python and the real Piper voice.
mv "$pack/run-reader" "$pack/run-reader.production"
cat >"$pack/run-reader" <<'WRAPPER'
#!/bin/sh
set -eu
test "$1" = --assets
test "$2" = "$SOUND_TEST_MANAGED_READER_ASSETS"
printf '%s\n' "$$" > "$2/managed-recovery.pid"
exec "$(dirname -- "$0")/run-reader.production" "$@"
WRAPPER
chmod +x "$pack/run-reader"
probe recovery "$stage/tts" "$module" "$data" managed_recovery en_US-amy-low
grep -Fx 'SOUND_MANAGED_RECOVERY_REAPED=1' "$stage/recovery.log"
mv -f "$pack/run-reader.production" "$pack/run-reader"
cmp "$root/tools/reader-runtime/run-reader" "$pack/run-reader"
if [[ -n "$archive" ]]; then
    output_tmp=$(mktemp "$(dirname "$archive")/.sound-speech.XXXXXX")
    tar -C "$package" -czf "$output_tmp" bin data
    tar -C "$package" -df "$output_tmp"
    # Do not replace an existing output even if it appeared during testing.
    mv -n -- "$output_tmp" "$archive"
    test ! -e "$output_tmp"
    output_tmp=
    sha256sum "$archive"
fi
echo SOUND_LOCAL_SPEECH_STAGE_PASS=1
