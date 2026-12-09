#!/usr/bin/env bash
# Explicit local worker launch. No daemon installation, download or fallback.
set -euo pipefail
if [[ $# -lt 1 || $# -gt 2 ]]; then
    echo "Usage: $0 WORKER_EXECUTABLE [MODEL_DIRECTORY]" >&2; exit 2
fi
worker="$1"
[[ -f "$worker" && -x "$worker" ]] || { echo "Worker is not executable: $worker" >&2; exit 2; }
: "${XDG_RUNTIME_DIR:?Private runtime directory required}"
if [[ $# -eq 2 ]]; then
    model="$2"
else
    command -v zenity >/dev/null || { echo 'Provide MODEL_DIRECTORY or install Zenity.' >&2; exit 2; }
    model="$(zenity --file-selection --directory --title='Select a converted RAVE model directory')" || exit 0
fi
[[ -s "$model/config.json" && -s "$model/model.safetensors" ]] || {
    echo 'Select a directory containing config.json and model.safetensors.' >&2; exit 2;
}
if [[ -f "$model/ATTRIBUTION.md" ]]; then cat "$model/ATTRIBUTION.md"; fi
echo 'Use only model weights licensed for your intended use; this launcher does not grant model rights.'
socket="${SOUND_RAVE_SOCKET:-$XDG_RUNTIME_DIR/lll-sound-rave.sock}"
echo "RAVE socket: $socket"
exec "$worker" "$model" "$socket"
