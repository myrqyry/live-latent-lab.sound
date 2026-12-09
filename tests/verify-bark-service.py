"""The real private Bark service and its strict request contract."""
import http.client, io, json, os, socket, subprocess, sys, tempfile, time, wave
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from bark_tts_worker import validate
from tts_worker import speech_options
assert speech_options('bark',{})=={'seed':42,'temperature':.7,'fine_temperature':.5}
for voice,text in [('unknown','Hello'),('default',''),('default','a'*161),('default','café'),('default','bad\x00text')]:
    try:validate(voice,text)
    except ValueError:pass
    else:raise AssertionError('invalid input admitted')
if len(sys.argv)==4:
    binary,model,device=sys.argv[1:]
    with tempfile.TemporaryDirectory(prefix='sound-bark-test-') as tmp:
        path=Path(tmp)/'speech.sock'
        p=subprocess.Popen([sys.executable,str(Path(__file__).resolve().parents[1]/'tools/bark_tts_worker.py'),
            '--worker',binary,'--model',model,'--device',device,'--socket',str(path)])
        class Unix(http.client.HTTPConnection):
            def connect(self):
                self.sock=socket.socket(socket.AF_UNIX,socket.SOCK_STREAM)
                self.sock.settimeout(44);self.sock.connect(str(path))
        def request(endpoint,body=None):
            c=Unix('localhost')
            c.request('POST' if body is not None else 'GET',endpoint,None if body is None else json.dumps(body),{'Content-Type':'application/json'})
            r=c.getresponse();code=r.status;data=r.read();c.close();return code,data
        try:
            for _ in range(150):
                if path.is_socket():break
                assert p.poll() is None;time.sleep(.1)
            assert request('/healthz')[0]==200
            base={'model':'bark','voice':'default','input':'Hello from Sound.','response_format':'wav'}
            assert request('/v1/audio/speech',dict(base,voice='unknown'))[0]==400
            assert request('/v1/audio/speech',dict(base,options={'seed':-1}))[0]==400
            assert request('/v1/audio/speech',dict(base,input='x'*161))[0]==400
            code,data=request('/v1/audio/speech',base);assert code==200
            with wave.open(io.BytesIO(data)) as w:
                assert w.getframerate()==24000 and w.getnchannels()==1 and w.getsampwidth()==2
                assert w.getnframes()>2400 and any(w.readframes(w.getnframes()))
            plain=dict(base,input="It's fine.")
            code,audio=request('/v1/audio/speech',plain);assert code==200
            code,normalized=request('/v1/audio/speech',dict(plain,input="It’s fine."));assert code==200 and normalized==audio
            assert request('/v1/audio/speech',dict(base,input='a'*158+'…'))[0]==400
            print('BARK_SOCKET_REAL_PASS',device,len(data))
        finally:
            p.terminate()
            try:p.wait(timeout=2)
            except subprocess.TimeoutExpired:p.kill();p.wait()
print('BARK_CONTRACT_PASS')
