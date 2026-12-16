#!/usr/bin/env bash
# Isolated real libobs source and private HTTP/Unix-socket fixture. No models,
# external services, user profile writes or actual speech inference.
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
module="$(realpath "${1:?Pass a built TTS-enabled Sound module}")"
work="$(mktemp -d /tmp/sound-tts-managed-recovery.XXXXXX)"
trap 'rm -rf -- "$work"' EXIT
mkdir -p "$work/data/reader-runtime" "$work/assets"
cp -r "$root/data/locale" "$work/data/"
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
chmod +x "$work/data/reader-runtime/run-reader"
inc="$(pkg-config --variable=includedir libobs)/obs"
"${CXX:-c++}" -std=gnu++17 -O2 -pthread -I"$inc" "$root/tests/verify-tts-obs.cpp" $(pkg-config --libs libobs) -o "$work/probe"
SOUND_TEST_MANAGED_READER_ASSETS="$work/assets" LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 40 "$work/probe" "$module" "$work/data" managed_recovery en_US-amy-low
