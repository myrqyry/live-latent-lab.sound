#!/usr/bin/env bash
# Local candidate only; never replaces the installed OBS module.
set -euo pipefail
[[ $# == 5 ]] || { echo "Usage: $0 TFLM_ROOT FRONTEND_ROOT MODEL PIC_ARCHIVE WORK_DIR" >&2; exit 2; }
tflm="$(realpath "$1")"; front="$(realpath "$2")"; model="$(realpath "$3")"; archive="$(realpath "$4")"; work="$(realpath -m "$5")"
mkdir -p "$work"
cd "$(dirname "$0")/.."
cmake -S . -B "$work/build" -G Ninja -DSOUND_EXPERIMENTAL=ON -DSOUND_EFFECTS=micro_vad \
 -DSOUND_TFLM_ROOT="$tflm" -DSOUND_MICRO_FRONTEND_ROOT="$front" \
 -DSOUND_MICRO_VAD_MODEL="$model" -DSOUND_TFLM_PIC_ARCHIVE="$archive" -DCMAKE_BUILD_TYPE=Release
cmake --build "$work/build" -j3
python3 - "$front/tests/speech.wav" "$work/speech.pcm" <<'PY'
import wave, sys
with wave.open(sys.argv[1]) as w:
    assert (w.getnchannels(),w.getsampwidth(),w.getframerate(),w.getnframes())==(1,2,16000,48000)
    with open(sys.argv[2],"wb") as out: out.write(w.readframes(48000))
PY
inc="$(pkg-config --variable=includedir libobs)/obs"
"${CXX:-c++}" -std=gnu++17 -O2 -I"$inc" tests/verify-micro-vad-obs.cpp $(pkg-config --libs libobs) -pthread -o "$work/check"
for hz in 48000 44100; do
 SOUND_MICRO_VAD_TEST_RATE=$hz xvfb-run -a timeout 25 "$work/check" "$work/build/live-latent-lab-sound.so" "$PWD/data" "$work/speech.pcm"
done
