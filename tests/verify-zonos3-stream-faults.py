"""Fault injection at the reader boundary, not a model inference test."""
import http.server, socketserver, json, os, pathlib, struct, subprocess, sys, tempfile, threading, time
class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version='HTTP/1.1'
    def log_message(self,*_):pass
    def do_POST(self):
        obj=json.loads(self.rfile.read(int(self.headers['Content-Length'])))
        if self.path=='/v1/models/lease':
            self.send_response(200);self.send_header('Content-Length','2');self.end_headers();self.wfile.write(b'{}');return
        assert self.path=='/v1/audio/stream'
        text=obj['input'];self.close_connection=True
        self.send_response(200);self.send_header('Connection','close');self.send_header('X-Sound-TTS-Options','1');self.send_header('Transfer-Encoding','chunked')
        self.send_header('Content-Type','audio/pcm;rate=48000;encoding=signed-int;bits=16' if text.startswith('Hello') else 'audio/pcm;rate=44100;encoding=signed-int;bits=16');self.end_headers()
        if os.getenv("SOUND_ZONOS3_TEST_BOUNDARY_DELAY") and not text.startswith("First sentence"):
            time.sleep(4 if os.getenv("SOUND_ZONOS3_TEST_BOUNDARY_TIMEOUT") else 1.6)
        frames=22050 if text.startswith('Starved') else 44100
        data=struct.pack('<h',1000)*frames
        try:
            self.wfile.write(('%x\r\n'%len(data)).encode()+data+b'\r\n');self.wfile.flush()
            if text.startswith('Truncated'):return
            if text.startswith('Starved'):time.sleep(1.3)
            self.wfile.write(b'0\r\n\r\n')
        except OSError:pass
class Server(socketserver.ThreadingUnixStreamServer):
    daemon_threads=True
with tempfile.TemporaryDirectory(prefix='zonos-faults-') as d:
    rt=pathlib.Path(d);(rt/'lll-sound-tts').mkdir(mode=0o700)
    with Server(str(rt/'lll-sound-tts/speech.sock'),Handler) as server:
        thread=threading.Thread(target=server.serve_forever,daemon=True);thread.start()
        try:
            env={**os.environ,'XDG_RUNTIME_DIR':d,'SOUND_ZONOS3_TEST_STREAM_FAULT':'1','QT_QPA_PLATFORM':'offscreen'}
            subprocess.run(['xvfb-run','-a','timeout','60',*sys.argv[1:],'zonos3','Savannah_en-American_F_1'],env=env,check=True)
        finally:server.shutdown();thread.join()
