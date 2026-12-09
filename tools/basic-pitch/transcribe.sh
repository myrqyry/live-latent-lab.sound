#!/usr/bin/env bash
# Decode a local recording to a bounded scratch PCM file, then transcribe.
set -euo pipefail
if [[ $# != 5 && $# != 8 ]]; then
 echo "Usage: $0 WORKER MODEL.onnx INPUT_AUDIO NEW.mid --cpu|--cuda|--cuda-hybrid [FRAME_THRESHOLD ONSET_THRESHOLD MIN_NOTE_MS]" >&2
 exit 2
fi
worker="$1"; model="$2"; input="$3"; output="$4"; shift 4
[[ -x "$worker" && -f "$model" && -f "$input" ]] || { echo 'Missing executable, model or local audio file.' >&2; exit 2; }
[[ "$output" == *.mid || "$output" == *.midi ]] || { echo 'Use a .mid or .midi output filename.' >&2; exit 2; }
[[ ! -e "$output" && ! -L "$output" ]] || { echo 'Output must be a new file.' >&2; exit 2; }
case "$1" in --cpu|--cuda|--cuda-hybrid) ;; *) echo 'Choose device explicitly.' >&2;exit 2;; esac
command -v ffmpeg >/dev/null
# Caller may choose a spacious disk using SOUND_BASIC_PITCH_SCRATCH.
scratch="${SOUND_BASIC_PITCH_SCRATCH:-${TMPDIR:-/tmp}}"
work=$(mktemp -d "$scratch/basic-pitch-XXXXXX")
trap 'rm -f -- "$work/input.f32"; rmdir -- "$work"' EXIT
# Decode slightly past the hard duration limit, so oversized inputs are
# rejected by the worker rather than silently shortened.
ffmpeg -nostdin -hide_banner -loglevel error -i "$input" -map 0:a:0 -vn -t 600.1 -ar 22050 -ac 1 -f f32le "$work/input.f32"
"$worker" "$model" "$work/input.f32" "$output" "$@"
