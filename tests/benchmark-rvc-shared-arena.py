#!/usr/bin/env python3
"""Real RVS1 worker, default compact per-session arena vs shared CUDA arena."""
import argparse,json,os,socket,struct,subprocess,time
from pathlib import Path
import numpy as np
from rvc_mixed_trace import distribution

def memory(pid):
    text=subprocess.check_output(["nvidia-smi","--query-compute-apps=pid,used_memory","--format=csv,noheader,nounits","-i","0"],text=True,timeout=3)
    return sum(int(v) for row in text.splitlines() for k,v in [row.split(",")] if int(k)==pid)

def run(worker,model,pcm,shared,log):
    env={**os.environ,"SOUND_RVC_STREAM_SHARED_ARENA":str(int(shared))}
    a,b=socket.socketpair();a.settimeout(45)
    with log.open("w+") as err:
        p=subprocess.Popen([str(worker),str(model)],stdin=b,stdout=subprocess.DEVNULL,stderr=err,env=env);b.close()
        def take(n):
            out=bytearray()
            while len(out)<n:
                part=a.recv(n-len(out))
                if not part:raise EOFError("worker closed; see "+str(log))
                out.extend(part)
            return out
        seq=0
        def call(x,pitch):
            nonlocal seq
            seq+=1
            a.sendall(struct.pack("<IIIIi",0x52565331,seq,2 if x is None else 1,0 if x is None else 2400,pitch))
            if x is not None:a.sendall(x.tobytes())
            assert struct.unpack("<IIII",take(16))==(0x52565331,seq,0,0 if x is None else 6000)
            y=np.frombuffer(take(0 if x is None else 24000),dtype="<f4").copy()
            assert np.isfinite(y).all() and (not len(y) or np.max(np.abs(y))<=1)
            return y
        try:
            t=time.monotonic()
            for i in range(12):call(pcm[i%len(pcm)],0)
            warm=time.monotonic()-t
            call(None,0)
            times=[];outputs=[]
            for i in range(80):
                t=time.monotonic()
                y=call(pcm[i%len(pcm)],(0,3,-3,12,-12)[i//16])
                times.append((time.monotonic()-t)*1000);outputs.append(y)
            resident=memory(p.pid)
            a.shutdown(socket.SHUT_WR)
            assert p.wait(timeout=10)==0
        finally:
            a.close()
            if p.poll() is None:p.terminate();p.wait(timeout=10)
        err.seek(0)
        text=err.read()
        assert "RVC_CUDA_ARENA_MODE="+("shared" if shared else "session") in text,text
        assert resident>0
        out=np.concatenate(outputs)
        assert np.sqrt(np.mean(out*out))>.001
        return dict(mode="shared" if shared else "session",warm_s=warm,steady_vram_mib=resident,processing=distribution(times),rms=float(np.sqrt(np.mean(out*out)))),out

def main():
    p=argparse.ArgumentParser(description=__doc__)
    for n in ("worker","model","speech","evidence"):p.add_argument(n,type=Path)
    p.add_argument("--diagnostic",action="store_true",help="Complete all four trials even if PCM parity fails; still exit nonzero.")
    a=p.parse_args()
    a.evidence.mkdir(parents=True,exist_ok=False)
    # Real 48 kHz speech fixture, downsample with deterministic 3:1
    # averaging for the native 16 kHz wire fixture.
    x=np.fromfile(a.speech,dtype="<f4");x=x[:len(x)//3*3].reshape(-1,3).mean(axis=1)
    pcm=np.resize(x,2400*80).reshape(-1,2400).astype("<f4")
    ref=None;results=[];outputs=[]
    for i,shared in enumerate((False,True,True,False)):
        free=int(subprocess.check_output(["nvidia-smi","--query-gpu=memory.free","--format=csv,noheader,nounits","-i","0"],text=True,timeout=3))
        if free<4096:raise RuntimeError(f"GPU guard: {free} MiB")
        m,y=run(a.worker,a.model,pcm,shared,a.evidence/f"{i}.log")
        if ref is None:ref=y
        m["unequal_pcm"]=int(np.count_nonzero(ref!=y));m["max_abs_error"]=float(np.max(np.abs(ref-y)))
        m["against_previous"]=[dict(trial=j,unequal=int(np.count_nonzero(previous!=y)),max_abs=float(np.max(np.abs(previous-y))),rms_error=float(np.sqrt(np.mean((previous-y)**2)))) for j,previous in enumerate(outputs)]
        outputs.append(y)
        results.append(m)
        (a.evidence/"results.json").write_text(json.dumps(results,indent=2)+"\n")
        print(json.dumps(m),flush=True)
        if m["unequal_pcm"] and not a.diagnostic:raise ValueError("PCM parity failed")
    if any(m["unequal_pcm"] for m in results):raise ValueError("PCM parity failed")
if __name__=="__main__":main()
