#!/usr/bin/env bash
# Real libobs playback, deterministic delayed Edge-compatible HTTP fixture.
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
module="$(realpath "${1:?Pass the built Sound plugin}")"
data="$(realpath "${2:-$root/data}")"
mode="${3:-prefetch}"
case "$mode" in prefetch|prefetch_slow|prefetch_cancel) ;; *) exit 2 ;; esac
work="$(mktemp -d /tmp/sound-prefetch.XXXXXX)"
echo "Evidence: $work"
pid=""
trap 'if [[ -n "$pid" ]]; then kill "$pid" 2>/dev/null || true; wait "$pid" 2>/dev/null || true; fi' EXIT
export XDG_RUNTIME_DIR="$work"
mkdir -m700 "$work/lll-sound-edge"
python3 - "$work/lll-sound-edge/speech.sock" "$mode" >"$work/server.log" 2>&1 <<'PY' &
import http.server, socketserver, sys, time, wave, io, math, struct, threading
buf=io.BytesIO()
with wave.open(buf,'wb') as w:
    w.setparams((1,2,24000,0,'NONE','not compressed'))
    w.writeframes(b''.join(struct.pack('<h',int(4000*math.sin(i*2*math.pi*440/24000))) for i in range(72000)))
pcm=buf.getvalue()
requests=0
lock=threading.Lock()
class Handler(http.server.BaseHTTPRequestHandler):
    def address_string(self): return "local-fixture"
    def do_POST(self):
        self.rfile.read(int(self.headers['Content-Length']))
        if self.path!='/v1/audio/speech':
            self.send_error(404)
            return
        global requests
        with lock:
            requests+=1
            n=requests
        print("request",n,flush=True)
        time.sleep(4.2 if n==2 and sys.argv[2]!="prefetch" else 1.2)
        try:
            self.send_response(200)
            self.send_header('X-Sound-TTS-Options','1')
            self.send_header('Content-Length',str(len(pcm)))
            self.end_headers()
            self.wfile.write(pcm)
        except (BrokenPipeError, ConnectionResetError):
            # Expected when the source cancels a prefetched HTTP request.
            pass
with socketserver.ThreadingUnixStreamServer(sys.argv[1],Handler) as server:
    server.serve_forever()
PY
pid=$!
for i in $(seq 1 100); do [[ -S "$work/lll-sound-edge/speech.sock" ]] && break; kill -0 "$pid"; sleep .05; done
test -S "$work/lll-sound-edge/speech.sock"
inc="$(pkg-config --variable=includedir libobs)/obs"
"${CXX:-c++}" -std=gnu++17 -O2 -pthread -I"$inc" "$root/tests/verify-tts-obs.cpp" $(pkg-config --libs libobs) -o "$work/probe"
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a timeout 30 "$work/probe" "$module" "$data" "$mode" unused >"$work/probe.log" 2>&1 || { tail -60 "$work/probe.log"; exit 1; }
if [[ "$mode" == prefetch_cancel ]]; then
    grep -F 'SOUND_TTS_PREFETCH_CANCEL' "$work/probe.log" | grep -F 'pass=1'
    test "$(grep -c '^request ' "$work/server.log")" -eq 3
elif [[ "$mode" == prefetch_slow ]]; then
    test "$(grep -c '^request ' "$work/server.log")" -eq 2
    grep -F 'SOUND_TTS_PREFETCH_OBS' "$work/probe.log" | grep -F 'pass=1'
    grep -F 'SOUND_TTS_PREFETCH_REBUFFER' "$work/probe.log"
else
    test "$(grep -c '^request ' "$work/server.log")" -eq 2
    grep -F 'SOUND_TTS_PREFETCH_OBS' "$work/probe.log" | grep -F 'pass=1'
    if grep -F "TS_SMOOTHING_THRESHOLD" "$work/probe.log"; then exit 1; fi
fi
