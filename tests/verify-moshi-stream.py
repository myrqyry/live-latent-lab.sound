"""Actual local CUDA stream acceptance; preserve the existing WAV endpoint."""
import http.client,io,json,os,pathlib,socket,subprocess,sys,tempfile,time,wave
root=pathlib.Path(__file__).resolve().parents[1]
worker,runtime,models=map(pathlib.Path,sys.argv[1:4])
with tempfile.TemporaryDirectory(prefix='moshi-stream-') as work:
    path=work+'/speech.sock';log=pathlib.Path(work)/'server.log'
    with log.open('w') as output:
        server=subprocess.Popen([sys.executable,'-B',str(root/'tools/tts_worker.py'),'--mode','reader','--assets',str(models),'--socket',path,'--moshi-worker',str(worker),'--moshi-runtime',str(runtime),'--moshi-model-root',str(models)],stdout=output,stderr=subprocess.STDOUT)
    class Connection(http.client.HTTPConnection):
        def connect(self):
            self.sock=socket.socket(socket.AF_UNIX,socket.SOCK_STREAM);self.sock.settimeout(45);self.sock.connect(path)
    def request(text,stream=False):
        c=Connection('localhost');c.request('POST','/v1/audio/'+('stream' if stream else 'speech'),json.dumps(dict(model='moshi_native',voice='default',input=text,response_format='pcm16' if stream else 'wav',retention_ttl=20)),{'Content-Type':'application/json'});return c,c.getresponse()
    def wait(fn,seconds=10):
        until=time.monotonic()+seconds
        while time.monotonic()<until:
            if fn():return
            time.sleep(.05)
        raise AssertionError('condition timed out')
    phrase='The quick brown fox jumps over the lazy dog.'
    try:
        wait(lambda:os.path.exists(path) or server.poll() is not None)
        assert server.poll() is None
        c,r=request(phrase);assert r.status==200;rdata=r.read();c.close()
        with wave.open(io.BytesIO(rdata)) as w:expected=w.readframes(w.getnframes())
        t=time.monotonic();c,r=request(phrase,True);assert r.status==200,(r.status,r.read())
        assert r.getheader('Content-Type')=='audio/pcm;rate=24000;encoding=signed-int;bits=16'
        assert r.getheader('Transfer-Encoding')=='chunked'
        first=r.read(3840);first_time=time.monotonic()-t
        assert len(first)==3840
        rest=r.read();total=time.monotonic()-t;c.close()
        assert first+rest==expected
        assert total-first_time>0.5,(first_time,total)
        print(f'SOUND_MOSHI_STREAM first={first_time:.3f} total={total:.3f} frames={len(expected)//2} identical=1',flush=True)
        c,r=request('This longer sentence verifies that cancelling the streaming speech request releases the resident native worker without stale output.',True)
        assert r.status==200 and len(r.read(3840))==3840
        r.close();c.close();wait(lambda:'SOUND_MOSHI_CANCELLED' in log.read_text())
        c,r=request('Recovery works.');assert r.status==200 and r.read().startswith(b'RIFF');c.close()
        assert log.read_text().count('SOUND_MOSHI_READY pid=')==2
        print('SOUND_MOSHI_STREAM_PASS=1',flush=True)
    finally:
        server.terminate()
        try:server.wait(timeout=3)
        except subprocess.TimeoutExpired:server.kill();server.wait()
        print(log.read_text())
