"""Actual private reader integration test; supplied pinned local assets only."""
import http.client,io,json,os,pathlib,socket,subprocess,sys,tempfile,time,wave
root=pathlib.Path(__file__).resolve().parents[1]
worker,runtime,models=map(pathlib.Path,sys.argv[1:4])
with tempfile.TemporaryDirectory(prefix='moshi-reader-') as work:
    path=work+'/speech.sock'
    log=pathlib.Path(work)/'server.log'
    with log.open('w') as output:
        server=subprocess.Popen([sys.executable,'-B',str(root/'tools/tts_worker.py'),'--mode','reader','--assets',str(models),'--socket',path,'--moshi-worker',str(worker),'--moshi-runtime',str(runtime),'--moshi-model-root',str(models)],stdout=output,stderr=subprocess.STDOUT)
    class Connection(http.client.HTTPConnection):
        def connect(self):
            self.sock=socket.socket(socket.AF_UNIX,socket.SOCK_STREAM);self.sock.settimeout(45);self.sock.connect(path)
    def request(route,body=None):
        c=Connection('localhost')
        try:
            c.request('GET' if body is None else 'POST',route,None if body is None else json.dumps(body),{'Content-Type':'application/json'})
            r=c.getresponse();return r.status,r.read()
        finally:c.close()
    def status():return json.loads(request('/v1/models/status')[1])['loaded']
    def speech(text,**kwargs):return dict(model='moshi_native',voice='default',input=text,response_format='wav',retention_ttl=20,**kwargs)
    def wait(fn,seconds=8):
        until=time.monotonic()+seconds
        while time.monotonic()<until:
            if fn():return
            time.sleep(.1)
        raise AssertionError('condition timed out')
    try:
        wait(lambda:os.path.exists(path) or server.poll() is not None)
        assert server.poll() is None,log.read_text()
        assert request('/v1/audio/speech',speech('Hello.',options={'speed':2}))[0]==400
        assert request('/v1/audio/speech',dict(speech('Hello.'),voice='unknown'))[0]==400
        assert request('/v1/audio/speech',speech('こんにちは'))[0]==400
        assert not status()
        waves=[]
        for phrase in ('The quick brown fox jumps over the lazy dog.','Hello from Live Latent Lab.','The quick brown fox jumps over the lazy dog.'):
            code,audio=request('/v1/audio/speech',speech(phrase));assert code==200,(code,audio[:100])
            with wave.open(io.BytesIO(audio)) as w:assert (w.getframerate(),w.getnchannels(),w.getsampwidth())==(24000,1,2) and any(w.readframes(w.getnframes()))
            waves.append(audio)
        assert waves[0]==waves[2]!=waves[1]
        assert status()==['moshi_native']
        assert log.read_text().count('SOUND_MOSHI_READY pid=')==1
        # Abandon an active fourth request. The child must be retired and a subsequent request recover.
        c=Connection('localhost');c.request('POST','/v1/audio/speech',json.dumps(speech('This longer sentence checks cancellation while speech is being synthesized. '*4)),{'Content-Type':'application/json'})
        wait(lambda:'SOUND_MOSHI_REQUEST 4' in log.read_text());c.close()
        wait(lambda:'SOUND_MOSHI_CANCELLED' in log.read_text());assert not status()
        code,audio=request('/v1/audio/speech',dict(speech('Recovery works.'),retention_ttl=0));assert code==200,(code,audio[:100])
        wait(lambda:not status());assert log.read_text().count('SOUND_MOSHI_READY pid=')==2
        # A Keep warm lease cannot retain this experimental GPU worker indefinitely.
        lease=dict(model='moshi_native',client='idle-fixture',action='acquire',ttl=-1)
        assert request('/v1/models/lease',lease)[0]==200
        code,audio=request('/v1/audio/speech',speech('Idle eviction test.'));assert code==200,(code,audio[:100])
        assert status()==['moshi_native']
        start=time.monotonic();wait(lambda:not status(),25)
        elapsed=time.monotonic()-start
        assert 18<=elapsed<=25,elapsed
        print(f'SOUND_MOSHI_HARD_IDLE seconds={elapsed:.2f}',flush=True)
        lease['action']='release';assert request('/v1/models/lease',lease)[0]==200
        print('SOUND_MOSHI_READER_PASS=1 isolation=1 cancel=1 recovery=1 eviction=1')
    finally:
        server.terminate()
        try:server.wait(timeout=3)
        except subprocess.TimeoutExpired:server.kill();server.wait()
        print(log.read_text())
