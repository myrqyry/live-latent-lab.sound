#!/usr/bin/env python3
"""Actual helper: compare crop-only and combined modes across a changing stream."""
import argparse
import os
from pathlib import Path
import socket
import struct
import subprocess
import tempfile
import numpy as np
from dac44_child_trace import decode, encoder_reused

N=18432
HOP=4096
MAGIC=0x44414334
def worker(helper,root,partial,requests):
    with tempfile.TemporaryDirectory(prefix="dac44-encoder-wire-") as private:
        env={**os.environ,"SOUND_DAC44_LIVE_CROP":"1","SOUND_DAC44_LIVE_ENCODER":str(int(partial)),"SOUND_DAC44_CHILD_TRACE_DIR":private}
        a,b=socket.socketpair();a.settimeout(40)
        with tempfile.TemporaryFile() as errors:
            p=subprocess.Popen([str(helper),str(root),"cuda"],stdin=b,stdout=subprocess.DEVNULL,stderr=errors,env=env);b.close()
            def take(n):
                out=bytearray()
                while len(out)<n:
                    part=a.recv(n-len(out))
                    if not part:raise EOFError("worker closed")
                    out.extend(part)
                return out
            result=[]
            try:
                for seq,(pcm,edit) in enumerate(requests,1):
                    a.sendall(struct.pack("<7I",MAGIC,seq,N,*edit)+pcm.astype("<f4").tobytes())
                    assert struct.unpack("<4I",take(16))==(MAGIC,seq,0,N)
                    out=np.frombuffer(take(N*4),dtype="<f4").copy()
                    assert np.all(np.isfinite(out)) and np.max(np.abs(out))<=1
                    result.append(out)
            finally:
                a.close()
                try:p.wait(timeout=10)
                except subprocess.TimeoutExpired:p.kill();p.wait()
            errors.seek(0);log=errors.read().decode(errors="replace")
        if not requests:return result,p.returncode,log,set()
        assert p.returncode==0,log
        assert f"DAC44_ENCODER_MODE={'partial-v1' if partial else 'full'}" in log,log
        paths=list(Path(private).glob("dac44-child-*.bin"));assert len(paths)==1
        data=paths[0].read_bytes();assert len(decode(data))==len(requests)
        return result,p.returncode,log,encoder_reused(data)

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("helper",type=Path);p.add_argument("root",type=Path);p.add_argument("speech",type=Path);a=p.parse_args()
    rng=np.random.default_rng(824);n=N+35*HOP
    speech=np.resize(np.fromfile(a.speech,dtype="<f4"),n)
    t=np.arange(n)/44100
    stream=np.clip(.6*speech+.2*np.sin(2*np.pi*173*t)+.12*rng.normal(size=n),-1,1).astype("<f4")
    requests=[]
    for i in range(36):
        pcm=stream[i*HOP:i*HOP+N].copy()
        if i==17:pcm[5000]=.5 if pcm[5000]!=.5 else -.5
        requests.append((pcm,[900 if i<12 else 250 if i<24 else 100,int(8<=i<16 or 24<=i<32),4,50 if i%2 else 100]))
    baseline,_,_,full_reuse=worker(a.helper,a.root,False,requests)
    candidate,_,_,reuse=worker(a.helper,a.root,True,requests)
    expected=set(range(2,37))-{18,19}
    assert not full_reuse and reuse==expected,(reuse,expected)
    error=max(float(np.max(np.abs(x-y))) for x,y in zip(baseline,candidate))
    unequal=sum(int(np.count_nonzero(x!=y)) for x,y in zip(baseline,candidate))
    assert unequal==0, (error,unequal)
    # Crop model must be present before the encoder package check runs.
    with tempfile.TemporaryDirectory(prefix="dac44-encoder-negative-") as temp:
        root=Path(temp);split=root/"split-v1";split.mkdir()
        (split/"live-crop-v1").symlink_to((a.root/"split-v1/live-crop-v1").resolve())
        _,rc,log,_=worker(a.helper,root,True,[])
        assert rc and "Unqualified DAC44 live encoder manifest" in log,log
        pkg=split/"live-encoder-v1";pkg.mkdir()
        (pkg/"manifest.txt").write_bytes((a.root/"split-v1/live-encoder-v1/manifest.txt").read_bytes())
        (pkg/"encoder-seed.onnx").write_bytes(b"bad")
        _,rc,log,_=worker(a.helper,root,True,[])
        assert rc and "Unqualified DAC44 live encoder size" in log,log
        with (pkg/"encoder-seed.onnx").open("wb") as f:f.truncate(90550164)
        _,rc,log,_=worker(a.helper,root,True,[])
        assert rc and "Unqualified DAC44 live encoder hash" in log,log
    print(f"DEVICE_ENCODER_WIRE_PASS requests={len(requests)} reuses={len(reuse)} reseeds={len(requests)-len(reuse)} unequal={unequal} max_error={error} negative=3")
if __name__=="__main__":main()
