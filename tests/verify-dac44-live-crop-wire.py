#!/usr/bin/env python3
"""Actual isolated worker wire comparison; no production OBS profile."""
import argparse, os, pathlib, socket, struct, subprocess, tempfile
import numpy as np
MAGIC=0x44414334
N=18432
A,B=6128,12304
def worker(helper,root,mode,requests):
    parent,child=socket.socketpair()
    parent.settimeout(40)
    env={**os.environ,"SOUND_DAC44_LIVE_CROP":mode}
    env.pop("SOUND_DAC44_CHILD_TRACE_DIR",None)
    p=subprocess.Popen([str(helper),str(root),"cuda"],stdin=child,stdout=subprocess.DEVNULL,stderr=subprocess.PIPE,env=env)
    child.close()
    def exact(n):
        data=bytearray()
        while len(data)<n:
            part=parent.recv(n-len(data))
            if not part:raise EOFError("worker closed")
            data.extend(part)
        return data
    outputs=[]
    try:
        for seq,(pcm,edit) in enumerate(requests,1):
            parent.sendall(struct.pack("<7I",MAGIC,seq,N,*edit)+pcm.astype("<f4").tobytes())
            assert struct.unpack("<4I",exact(16))==(MAGIC,seq,0,N)
            outputs.append(np.frombuffer(exact(N*4),dtype="<f4").copy())
    except (OSError,EOFError):
        if requests:raise
    finally:
        parent.close()
        try:_,err=p.communicate(timeout=10)
        except subprocess.TimeoutExpired:p.kill();_,err=p.communicate()
    return outputs,p.returncode,err.decode(errors="replace")
def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("helper",type=pathlib.Path);p.add_argument("root",type=pathlib.Path);p.add_argument("speech",type=pathlib.Path);a=p.parse_args()
    speech=np.fromfile(a.speech,dtype="<f4")
    rng=np.random.default_rng(728);t=np.arange(N)/44100
    requests=[]
    for i in range(12):
        x=[np.resize(speech,N),np.zeros(N),.6*np.sin(2*np.pi*440*t),rng.uniform(-.9,.9,N)][i%4]
        requests.append((np.clip(x,-1,1),[900 if i<4 else 250 if i<8 else 100,0 if i<4 else 1,2+i%7,0 if i<4 else 50 if i<8 else 100]))
    full,rc,log=worker(a.helper,a.root,"0",requests);assert rc==0 and "DAC44_DECODER_MODE=full" in log,log
    crop,rc,log=worker(a.helper,a.root,"1",requests);assert rc==0 and "DAC44_DECODER_MODE=live-crop-v1" in log,log
    maxerr=max(float(np.max(np.abs(x[A:B]-y[A:B]))) for x,y in zip(full,crop))
    assert maxerr<1e-4 and all(np.all(y[:A]==0) and np.all(y[B:]==0) for y in crop)
    with tempfile.TemporaryDirectory(prefix="dac44-crop-negative-") as temp:
        # Missing crop must fail explicitly, not execute the full decoder.
        _,rc,log=worker(a.helper,pathlib.Path(temp),"1",[])
        assert rc!=0 and "Unqualified DAC44 live crop manifest" in log,log
        target=pathlib.Path(temp)/"split-v1/live-crop-v1";target.mkdir(parents=True)
        (target/"manifest.txt").write_bytes((a.root/"split-v1/live-crop-v1/manifest.txt").read_bytes())
        (target/"decoder.onnx").write_bytes(b"invalid")
        _,rc,log=worker(a.helper,pathlib.Path(temp),"1",[])
        assert rc!=0 and "Unqualified DAC44 live crop size" in log,log
        with (target/"decoder.onnx").open("wb") as f:f.truncate(216458604)
        _,rc,log=worker(a.helper,pathlib.Path(temp),"1",[])
        assert rc!=0 and "Unqualified DAC44 live crop hash" in log,log
    print(f"DAC44_CROP_WIRE_PASS requests={len(requests)} max_error={maxerr:.9g} missing_and_invalid_rejected=1")
if __name__=="__main__":main()
