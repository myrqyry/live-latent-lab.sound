"""Real socket disconnect retires only that request's native child."""
import http.client, json, os, socket, subprocess, sys, tempfile, time, wave, io
from pathlib import Path
binary,model,device=sys.argv[1:]
def children(pid):
    return Path(f'/proc/{pid}/task/{pid}/children').read_text().split()
def wait(predicate,seconds=2):
    end=time.monotonic()+seconds
    while time.monotonic()<end:
        value=predicate()
        if value:return value
        time.sleep(.02)
    raise AssertionError('condition timed out')
with tempfile.TemporaryDirectory(prefix='bark-cancel-') as tmp:
    path=Path(tmp)/'speech.sock'
    launcher=os.environ.get("SOUND_TEST_PACKAGED_BARK")
    argv=([launcher,"--assets",os.environ["SOUND_TEST_PACKAGED_BARK_ASSETS"],"--socket",str(path),"--parent-pid",str(os.getpid())]
          if launcher else [sys.executable,str(Path(__file__).resolve().parents[1]/'tools/bark_tts_worker.py'),
                            '--worker',binary,'--model',model,'--device',device,'--socket',str(path)])
    p=subprocess.Popen(argv)
    class Unix(http.client.HTTPConnection):
        def connect(self):
            self.sock=socket.socket(socket.AF_UNIX,socket.SOCK_STREAM)
            self.sock.settimeout(44);self.sock.connect(str(path))
    base={'model':'bark','voice':'default','input':'Hello from Sound.','response_format':'wav'}
    def send(body):
        c=Unix('localhost')
        c.request('POST','/v1/audio/speech',json.dumps(body),{'Content-Type':'application/json'})
        return c
    def complete():
        c=send(base)
        try:
            r=c.getresponse();assert r.status==200
            with wave.open(io.BytesIO(r.read())) as w:assert w.getnframes()>2400
        finally:c.close()
    try:
        wait(path.is_socket,10)
        # Cold request: see the actual native PID, then close the caller.
        c=send(dict(base,input='The first day of winter arrived, and everyone in the little village gathered around the fire to tell stories and celebrate their friendship.'))
        pid=wait(lambda:children(p.pid),5)[0]
        t=time.monotonic();c.close()
        wait(lambda:not children(p.pid),2)
        print('BARK_COLD_CANCEL_SECONDS',time.monotonic()-t,flush=True)
        complete()
        pid=children(p.pid)[0]
        # A cancelled queued client must not cancel the active connected client.
        connected=send(base)
        time.sleep(.1)
        abandoned=send(base);abandoned.close()
        r=connected.getresponse();assert r.status==200
        with wave.open(io.BytesIO(r.read())) as w:assert w.getnframes()>2400
        connected.close()
        time.sleep(.2);assert children(p.pid)==[pid]
        print('BARK_QUEUED_CANCEL_ISOLATION_PASS',flush=True)
        # Warm request plus abandoned queued request. The latter must not load a new child.
        c=send(dict(base,input='The first day of winter arrived, and everyone in the little village gathered around the fire to tell stories and celebrate their friendship.'))
        time.sleep(.15)
        abandoned=send(base);abandoned.close()
        t=time.monotonic();c.close()
        wait(lambda:not children(p.pid),2)
        print('BARK_WARM_CANCEL_SECONDS',time.monotonic()-t,flush=True)
        time.sleep(.3);assert not children(p.pid)
        complete();assert children(p.pid)[0]!=pid
        print('BARK_CANCEL_RECOVERY_PASS',flush=True)
    finally:
        p.terminate()
        try:p.wait(timeout=3)
        except subprocess.TimeoutExpired:p.kill();p.wait()
