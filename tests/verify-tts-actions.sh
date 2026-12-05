#!/usr/bin/env bash
# Exercise the actual model and libobs, without touching the installed reader.
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
: "${SOUND_READER_PYTHON:?Set existing reader interpreter}"
: "${SOUND_READER_ASSETS:?Set existing ONNX reader assets}"
module="$(realpath "${1:?Pass the built Sound plugin}")"
data="$(realpath "${2:-$root/data}")"
test -r "$SOUND_READER_ASSETS/piper/en_US-amy-low.onnx"
work="$(mktemp -d /tmp/sound-tts-actions.XXXXXX)"
echo "Evidence: $work"
pid=""
cleanup(){ if [[ -n "$pid" ]];then kill "$pid" 2>/dev/null||true;wait "$pid" 2>/dev/null||true;fi; }
trap cleanup EXIT
export XDG_RUNTIME_DIR="$work"
mkdir -m700 "$work/lll-sound-tts"
"$SOUND_READER_PYTHON" "$root/tools/tts_worker.py" --mode reader --assets "$SOUND_READER_ASSETS" --socket "$work/lll-sound-tts/speech.sock" --device cpu >"$work/server.log" 2>&1 & pid=$!
for i in $(seq 1 100);do [[ -S "$work/lll-sound-tts/speech.sock" ]]&&break;kill -0 "$pid";sleep .1;done
test -S "$work/lll-sound-tts/speech.sock"
inc="$(pkg-config --variable=includedir libobs)/obs"
"${CXX:-c++}" -std=gnu++17 -O2 -pthread -I"$inc" "$root/tests/verify-tts-obs.cpp" $(pkg-config --libs libobs) -o "$work/probe"
"${CXX:-c++}" -std=c++17 -O2 -I"$root/src" "$root/tests/verify-tts-text.cpp" -o "$work/text"
"$work/text"
for backend in actions piper local_delegate;do
  LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 80 "$work/probe" "$module" "$data" "$backend" en_US-amy-low >"$work/$backend.log" 2>&1 || { cat "$work/$backend.log" "$work/server.log";exit 1; }
done
grep -F 'SOUND_NATIVE_ACTIONS_PASS=1' "$work/actions.log"
grep -F 'SOUND_TTS_REAL_OBS backend=piper' "$work/piper.log" | grep -F 'pass=1'

grep -F 'SOUND_LOCAL_DELEGATE_PASS=1' "$work/local_delegate.log"
