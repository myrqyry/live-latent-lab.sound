"""Exercise one real resident worker, interleaved inputs, eviction and failure."""
import io,sys,time,wave,hashlib
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from bark_tts_worker import Engine
worker,model,device,out=sys.argv[1:]
out=Path(out);out.mkdir(exist_ok=True,parents=True)
engine=Engine(worker,model,device,idle_seconds=1)
def speak(text,seed=42,temp=.7):
    t=time.monotonic()
    b=engine.synthesize('bark','default',text,{'seed':seed,'temperature':temp,'fine_temperature':.5})
    with wave.open(io.BytesIO(b)) as w:
        assert (w.getframerate(),w.getnchannels(),w.getsampwidth())==(24000,1,2)
        assert w.getnframes()>2400 and any(w.readframes(w.getnframes()))
    print('BARK_RESIDENT',engine.child.pid,round(time.monotonic()-t,3),hashlib.sha256(b).hexdigest()[:12],flush=True)
    return b
try:
    a=speak('Hello, this is a local audio test.')
    pid=engine.child.pid
    b=speak('That was surprising! [laughter]',43,.8)
    assert engine.child.pid==pid
    c=speak('Hello, this is a local audio test.')
    assert engine.child.pid==pid and a==c and a!=b,'seed or graph state leaked between requests'
    (out/'speech.wav').write_bytes(a);(out/'expressive.wav').write_bytes(b)
    def rss():
        for line in Path(f'/proc/{pid}/status').read_text().splitlines():
            if line.startswith('VmRSS:'):return int(line.split()[1])
        raise AssertionError('RSS unavailable')
    baseline=rss()
    samples=[]
    for i in range(5):
        assert speak('Hello, this is a local audio test.')==a
        samples.append(rss())
    print('BARK_RESIDENT_RSS_KIB',baseline,samples,flush=True)
    assert max(samples)-baseline<128*1024,'resident RSS grew by more than 128 MiB after warmup'
    engine.child.kill();engine.child.wait()
    try:speak('Hello, this is a local audio test.')
    except RuntimeError:pass
    else:raise AssertionError('Dead worker silently retried')
    assert engine.child is None
    assert speak('Hello, this is a local audio test.')==a
    newpid=engine.child.pid;assert newpid!=pid
    time.sleep(1.1);engine.sweep();assert engine.child is None
    assert speak('Hello, this is a local audio test.')==a
    assert engine.child.pid!=newpid
finally:engine.close()
assert engine.child is None
print('BARK_RESIDENT_PASS')
