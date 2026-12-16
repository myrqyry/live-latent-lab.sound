#!/usr/bin/env bash
# Isolated real libobs source and worker recovery. Default: synthetic audio.
# Optional existing Python interpreter and local Piper assets: real inference.
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
if [[ $# != 1 && $# != 3 ]]; then
    echo "usage: $0 TTS-module [python-interpreter reader-model-directory]" >&2
    exit 2
fi
module="$(realpath "$1")"
work="$(mktemp -d /tmp/sound-tts-managed-recovery.XXXXXX)"
trap 'rm -rf -- "$work"' EXIT
mkdir -p "$work/data/reader-runtime" "$work/assets" "$work/home" "$work/config" "$work/cache" "$work/runtime"
chmod 700 "$work/runtime"
export HOME="$work/home" XDG_CONFIG_HOME="$work/config" XDG_CACHE_HOME="$work/cache" XDG_RUNTIME_DIR="$work/runtime"
export SOUND_TEST_MANAGED_READER_ASSETS="$work/assets"
cp -r "$root/data/locale" "$work/data/"
if [[ $# == 3 ]]; then
    # Preserve the virtual environment interpreter path, not its symlink target.
    export SOUND_TEST_REAL_READER_PYTHON="$(realpath -s "$2")"
    export SOUND_TEST_REAL_READER_WORKER="$root/tools/tts_worker.py"
    assets="$(realpath "$3")"
    test -x "$SOUND_TEST_REAL_READER_PYTHON"
    test -s "$assets/piper/en_US-amy-low.onnx"
    test -s "$assets/piper/en_US-amy-low.onnx.json"
    ln -s "$assets/piper" "$work/assets/piper"
    cat >"$work/data/reader-runtime/run-reader" <<'SH'
#!/bin/sh
set -eu
test "$1" = --assets
test "$2" = "$SOUND_TEST_MANAGED_READER_ASSETS"
printf '%s\n' "$$" > "$2/managed-recovery.pid"
export HF_HUB_OFFLINE=1 TRANSFORMERS_OFFLINE=1 PYTHONNOUSERSITE=1
exec "$SOUND_TEST_REAL_READER_PYTHON" -I -B -c 'import runpy,sys; from pathlib import Path; worker=Path(sys.argv.pop(1)); sys.path.insert(0,str(worker.parent)); runpy.run_path(str(worker),run_name="__main__")' "$SOUND_TEST_REAL_READER_WORKER" --mode reader --device cpu "$@" >>"$2/real-reader.log" 2>&1
SH
else
cat >"$work/data/reader-runtime/run-reader" <<'PY'
#!/usr/bin/env python3
import argparse
import http.server
import io
import os
import pathlib
import socketserver
import struct
import wave

p = argparse.ArgumentParser()
p.add_argument("--assets", required=True)
p.add_argument("--socket", required=True)
p.add_argument("--parent-pid", required=True)
args = p.parse_args()

class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_POST(self):
        self.rfile.read(int(self.headers.get("Content-Length", 0)))
        if self.path == "/v1/audio/speech":
            buffer = io.BytesIO()
            with wave.open(buffer, "wb") as audio:
                audio.setnchannels(1)
                audio.setsampwidth(2)
                audio.setframerate(48000)
                audio.writeframes(struct.pack("<h", 2000) * 24000)
            body = buffer.getvalue()
        else:
            body = b"{}"
        self.send_response(200)
        self.send_header("X-Sound-TTS-Options", "1")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

with socketserver.UnixStreamServer(args.socket, Handler) as server:
    pathlib.Path(args.assets, "managed-recovery.pid").write_text(str(os.getpid()))
    os.chmod(args.socket, 0o600)
    server.timeout = 0.2
    while os.getppid() == int(args.parent_pid):
        server.handle_request()
PY
fi
chmod +x "$work/data/reader-runtime/run-reader"
inc="$(pkg-config --variable=includedir libobs)/obs"
"${CXX:-c++}" -std=gnu++17 -O2 -pthread -I"$inc" "$root/tests/verify-tts-obs.cpp" $(pkg-config --libs libobs) -o "$work/probe"
status=0
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 40 "$work/probe" "$module" "$work/data" managed_recovery en_US-amy-low || status=$?
if [[ $# == 3 ]]; then
    if [[ -f "$work/assets/real-reader.log" ]]; then cat "$work/assets/real-reader.log"; fi
    if [[ "$status" == 0 ]]; then
        test "$(grep -c '^SOUND_TTS_PROVIDER model=piper selected=cpu$' "$work/assets/real-reader.log")" == 2
        echo SOUND_MANAGED_RECOVERY_REAL_PIPER_PASS=1
    fi
fi
exit "$status"
