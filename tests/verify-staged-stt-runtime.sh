#!/usr/bin/env bash
set -euo pipefail
[[ $# == 4 ]] || { echo "usage: $0 build whisper-model parakeet-model speech-wav" >&2; exit 2; }
build="$(realpath "$1")"; whisper="$(realpath "$2")"; parakeet="$(realpath "$3")"; wav="$(realpath "$4")"
root="$(cd "$(dirname "$0")/.." && pwd)"
stage="$(mktemp -d)"
trap 'rm -rf -- "$stage"' EXIT
cmake --install "$build" --prefix "$stage/package" >"$stage/install.log"
bin="$stage/package/bin/64bit"; data="$stage/package/data"
mp="$bin/stt-runtime/mediapipe"
test -s "$mp/libmediapipe-1.2.3.so" || { echo "SOUND_STT_PACKAGE_MISSING_MEDIAPIPE=1"; exit 1; }
(cd "$mp" && sha256sum --check --status <<'HASHES'
7ce8b23159d3fd4e8b727e35afbfb35f3d45d6bde1ec11cc01c316b3bf469f63  libmediapipe-1.2.3.so
8707eef0533987efc5b155d64761eeb6e20793f50b9bd1a68dad1cf4719d0ed8  LICENSE
876344a1cd797b05b0bccf8dd2ebb54a0a1dbf83fc2b379d1f3725c8a02d9186  NOTICE
HASHES
)
test -s "$bin/stt-runtime/LICENSE"
for lib in libwhisper.so.1 libggml.so.0 libggml-base.so.0 libggml-cpu.so.0; do
    test -s "$bin/stt-runtime/$lib"
    env -u LD_LIBRARY_PATH ldd "$bin/stt-runtime/$lib" >"$stage/links"
    ! grep -q 'not found' "$stage/links"
    if grep -E 'lib(ggml|whisper).* => ' "$stage/links" | grep -vF "$bin/stt-runtime/"; then exit 1; fi
done
inc="$(pkg-config --variable=includedir libobs)/obs"
c++ -std=gnu++17 -O2 -pthread -I"$inc" "$root/tests/verify-stt-obs.cpp" $(pkg-config --libs libobs) -o "$stage/stt"
ffmpeg -nostdin -v error -i "$wav" -ar 48000 -ac 1 -f f32le "$stage/jfk.raw"
mkdir -p "$stage/home" "$stage/config" "$stage/cache" "$stage/data"
export HOME="$stage/home" XDG_CONFIG_HOME="$stage/config" XDG_CACHE_HOME="$stage/cache" XDG_DATA_HOME="$stage/data"
unset LD_LIBRARY_PATH
export SOUND_TEST_WHISPER_DEVICE=cpu SOUND_TEST_PARAKEET_DEVICE=cpu
# No explicit runtime override, no sibling Sight installation.
xvfb-run -a timeout 120 "$stage/stt" "$bin/live-latent-lab-sound.so" "$data" "$parakeet" "$stage/jfk.raw" 48000 - "$whisper"
echo "SOUND_STAGED_STT_RUNTIME pass=1"
