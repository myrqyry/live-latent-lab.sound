#!/usr/bin/env bash
# Actual two-process audio path: GGUF -> C ABI sidecar -> AF_UNIX -> OBS source.
# Disposable libobs session; never launches or edits the user's OBS profile.
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
# Use caller-provided assets; no model/runtime fetch, no installed-plugin changes.
: "${AUDIOCPP_ROOT:?Set AUDIOCPP_ROOT to a compatible audio.cpp checkout}"
: "${AUDIOCPP_LIBRARY:?Set AUDIOCPP_LIBRARY to the built shared C API library}"
: "${MEANVC2_GGUF:?Set MEANVC2_GGUF to the local streaming checkpoint}"
: "${MEANVC2_SOURCE_WAV:?Set MEANVC2_SOURCE_WAV to a consented speech fixture}"
: "${MEANVC2_REFERENCE_WAV:?Set MEANVC2_REFERENCE_WAV to a consented reference fixture}"
audio_root="$(realpath "$AUDIOCPP_ROOT")"
audio_lib="$(realpath "$AUDIOCPP_LIBRARY")"
model="$(realpath "$MEANVC2_GGUF")"
source_wav="$(realpath "$MEANVC2_SOURCE_WAV")"
reference_wav="$(realpath "$MEANVC2_REFERENCE_WAV")"
audition_name="${MEANVC2_AUDITION_NAME:-converted-obs-sidecar.wav}"
if [[ "$audition_name" == */* || "$audition_name" != *.wav ]]; then
  echo "Invalid audition name (must be a .wav basename)" >&2; exit 2
fi
work="$(mktemp -d /tmp/lll-mvc2-integration-XXXXXX)"
pid=""
cleanup() {
  if [[ -n "$pid" ]]; then kill "$pid" 2>/dev/null || true; wait "$pid" 2>/dev/null || true; fi
  rm -rf "$work"
}
trap cleanup EXIT
for f in "$audio_root/include/audiocpp.h" "$audio_lib" "$model" \
         "$source_wav" "$reference_wav"; do
  if [[ ! -r "$f" ]]; then echo "MVC2_INTEGRATION_MISSING=$f" >&2; exit 2; fi
done
command -v ffmpeg >/dev/null
command -v xvfb-run >/dev/null
cc -std=c11 -O2 -Wall -Wextra -I"$root/src" "$root/tests/verify-meanvc2-reference-wav.c" -lm -o "$work/reference-wav-test"
"$work/reference-wav-test"
inc="$(pkg-config --variable=includedir libobs)/obs"
cmake -S "$root" -B "$work/build" -G Ninja -DFETCH_OBS=OFF \
  -DSOUND_EFFECTS=meanvc2_bridge -DSOUND_EXPERIMENTAL=ON \
  -DSOUND_MEANVC2_AUDIOCPP_ROOT="$audio_root" -DSOUND_MEANVC2_AUDIOCPP_LIBRARY="$audio_lib" \
  -DSOUND_TOOLS_MENU=OFF -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DCMAKE_INSTALL_PREFIX="$work/stage" -DOBS_PLUGIN_DESTINATION=bin/64bit \
  -DOBS_DATA_DESTINATION=data >"$work/configure.log"
cmake --build "$work/build" -j4 >"$work/build.log"
cmake --install "$work/build" >"$work/install.log"
module="$work/stage/bin/64bit/live-latent-lab-sound.so"
# Exercise the actual installed helper and its sibling runtime, not an
# independently compiled executable linked to the developer's build.
pack="$work/stage/data/meanvc2-native"
sidecar="$pack/sound-meanvc2-native"
test -x "$sidecar" || { echo "MVC2_PACKAGE_MISSING_HELPER=1"; exit 1; }
test -s "$pack/libaudiocpp.so.0"
test -s "$pack/LICENSE-audiocpp.txt"
test -s "$pack/LICENSE-ggml.txt"
for notice in cJSON libyaml sentencepiece absl protobuf-lite esaxx darts_clone; do
    test -s "$pack/LICENSE-$notice.txt"
done
env -u LD_LIBRARY_PATH ldd "$sidecar" > "$work/sidecar-links"
grep -F "libaudiocpp.so.0 => $pack/libaudiocpp.so.0 " "$work/sidecar-links"
if grep -E 'not found|libggml' "$work/sidecar-links"; then
    echo "MVC2_PACKAGE_UNEXPECTED_DEPENDENCY=1"; exit 1
fi
if find "$work/stage" -type f \( -iname '*.gguf' -o -iname '*.wav' -o -iname '*.onnx' \) -print -quit | grep -q .; then
    echo "MVC2_PACKAGE_UNEXPECTED_MODEL_OR_AUDIO=1"; exit 1
fi
unset LD_LIBRARY_PATH
echo "MVC2_PACKAGE_RUNTIME_RESOLVED=1"

if env -u LD_LIBRARY_PATH ldd "$module" | grep -E 'not found|libaudiocpp|libonnxruntime|libggml'; then
  echo "MVC2_INTEGRATION_UNEXPECTED_DEPENDENCY=1" >&2;exit 1
fi
c++ -std=gnu++17 -O2 -I"$inc" "$root/tests/verify-module-load.cpp" \
  -Wl,--no-as-needed -lobs-frontend-api $(pkg-config --libs libobs) -Wl,--as-needed \
  -o "$work/registry"
QT_QPA_PLATFORM=offscreen xvfb-run -a -s '-screen 0 1280x720x24' \
  timeout 20 "$work/registry" "$module" "$work/stage/data" meanvc2_bridge
c++ -std=gnu++17 -O2 -pthread -I"$inc" \
  "$root/tests/verify-meanvc2-obs-bridge.cpp" $(pkg-config --libs libobs) \
  -o "$work/audio-test"
ffmpeg -nostdin -hide_banner -loglevel error -y -i "$source_wav" \
   -ar 48000 -ac 1 -f f32le "$work/speech-48k.f32"
ffmpeg -nostdin -hide_banner -loglevel error -y -i "$reference_wav" \
   -ar 16000 -ac 1 -f f32le "$work/reference-16k.f32"
# No manually started helper or socket; normal model and reference WAV selection.
QT_QPA_PLATFORM=offscreen xvfb-run -a -s '-screen 0 1280x720x24' \
  timeout 90 "$work/audio-test" "$module" "$work/stage/data" \
  "$work/speech-48k.f32" "$model" "$reference_wav" --managed >"$work/managed.log" 2>&1 || {
    tail -45 "$work/managed.log" >&2; exit 1;
  }
grep -E 'MVC2_MANAGED_(READY|STOP)|MVC2_OBS_CAPTURE' "$work/managed.log"
grep -Eq 'MVC2_MANAGED_STOP .*reaped=1 pass=1' "$work/managed.log"
printf 'not a WAV' > "$work/bad.wav"
for scenario in bad-reference cancel; do
    ref="$reference_wav"
    if [[ "$scenario" == bad-reference ]]; then ref="$work/bad.wav"; fi
    QT_QPA_PLATFORM=offscreen xvfb-run -a -s '-screen 0 1280x720x24' \
      timeout 25 "$work/audio-test" "$module" "$work/stage/data" \
      "$work/speech-48k.f32" "$model" "$ref" "--managed-$scenario" >"$work/$scenario.log" 2>&1 || {
        tail -45 "$work/$scenario.log" >&2; exit 1;
      }
    grep -E 'MVC2_MANAGED_(CANCEL|BAD_REFERENCE) pass=1' "$work/$scenario.log"
done
# Before connecting a model, validate safe fail-open behavior: the bridge
# generates no invented audio when its separate sidecar is absent.
QT_QPA_PLATFORM=offscreen xvfb-run -a -s '-screen 0 1280x720x24' \
  timeout 25 "$work/audio-test" "$module" "$work/stage/data" \
  "$work/speech-48k.f32" "$work/server.sock" --expect-no-sidecar >"$work/no-sidecar.log" 2>&1 || {
    echo "MVC2_NO_SIDECAR_FALLBACK_FAILED=1" >&2
    tail -40 "$work/no-sidecar.log" >&2;exit 1;
  }
grep 'MVC2_OBS_CAPTURE' "$work/no-sidecar.log"
# Refuse to unlink a pre-existing socket path owned by another process.
touch "$work/occupied.sock"
if "$sidecar" "$model" "$work/reference-16k.f32" "$work/occupied.sock" \
    >"$work/occupied.log" 2>&1; then
  echo "MVC2_EXISTING_SOCKET_REJECTION_FAILED=1" >&2;exit 1
fi
test -f "$work/occupied.sock" || exit 1
echo "MVC2_EXISTING_SOCKET_REJECTED=1"
"$sidecar" "$model" "$work/reference-16k.f32" "$work/server.sock" >"$work/sidecar.log" 2>&1 &
pid="$!"
ready=0
for _ in $(seq 1 150); do
  if [[ -S "$work/server.sock" ]] && grep -q 'MVC2_READY' "$work/sidecar.log"; then ready=1;break; fi
  if ! kill -0 "$pid" 2>/dev/null; then break; fi
  sleep 0.2
done
if [[ "$ready" != 1 ]]; then
  echo "MVC2_SIDECAR_START_FAILED=1" >&2
  tail -35 "$work/sidecar.log" >&2;exit 1
fi
echo "MVC2_SIDECAR_READY=1"
QT_QPA_PLATFORM=offscreen xvfb-run -a -s '-screen 0 1280x720x24' \
  timeout 30 "$work/audio-test" "$module" "$work/stage/data" \
  "$work/speech-48k.f32" "$work/server.sock" "--capture-f32=$work/converted-obs.f32" >"$work/obs.log" 2>&1 || {
    echo "MVC2_OBS_TEST_FAILED=1" >&2;tail -60 "$work/obs.log" >&2
    tail -30 "$work/sidecar.log" >&2;exit 1;
  }
grep -E 'MVC2_OBS_CAPTURE' "$work/obs.log"
if [[ -n "$(printenv MEANVC2_AUDITION_DIR || :)" ]]; then
  mkdir -p "$MEANVC2_AUDITION_DIR"
  ffmpeg -nostdin -hide_banner -loglevel error -y -f f32le -ar 48000 -ac 1 -i "$work/converted-obs.f32" -c:a pcm_s16le "$MEANVC2_AUDITION_DIR/$audition_name"
  echo "MVC2_AUDITION_WAV=$MEANVC2_AUDITION_DIR/$audition_name"
fi
grep -E '^MVC2_READY|^MVC2_CLIENT|^MVC2_ERROR' "$work/sidecar.log" || true
echo "MVC2_TWO_PROCESS_OBS_PASS=1"
