"""Real Bark qualification, no synthetic fallback."""
import hashlib
import io
import os
import subprocess
import sys
import time
import wave
from array import array
from pathlib import Path

def run(worker,model,device,text):
    t=time.monotonic()
    p=subprocess.run([str(worker),str(model),device,'42','0.7','0.5'],input=text.encode('ascii'),
                     stdout=subprocess.PIPE,stderr=subprocess.PIPE,timeout=120)
    assert p.returncode==0,p.stderr.decode(errors='replace')[-3000:]
    assert text.encode() not in p.stderr, 'Prompt leaked to worker diagnostics'
    with wave.open(io.BytesIO(p.stdout)) as w:
        assert (w.getframerate(),w.getnchannels(),w.getsampwidth())==(24000,1,2)
        n=w.getnframes()
        assert 2400<=n<=16*24000,n
        pcm=array('h',w.readframes(n))
        assert len(pcm)==n and max(abs(x) for x in pcm)>50
        rms=(sum(x*x for x in pcm)/len(pcm))**.5/32768
        assert rms>.001
    print('BARK_REAL',device,'seconds',n/24000,'wall',round(time.monotonic()-t,3),'rms',rms,flush=True)
    print(p.stderr.decode(errors='replace')[-2500:],flush=True)
    return p.stdout

if __name__=='__main__':
    worker,model,device,out=map(Path,sys.argv[1:5])
    a=run(worker,model,str(device),'Hello, this is a local audio test.')
    b=run(worker,model,str(device),'That was surprising! [laughter]')
    assert a!=b
    out.mkdir(parents=True,exist_ok=True)
    (out/'speech.wav').write_bytes(a);(out/'expressive.wav').write_bytes(b)
    for text in (b'',b'a'*161,b'bad\x00text',b'\xff'):
        p=subprocess.run([str(worker),str(model),str(device),'42','0.7','0.5'],input=text,capture_output=True,timeout=5)
        assert p.returncode!=0 and not p.stdout
    print('BARK_REAL_PASS')
