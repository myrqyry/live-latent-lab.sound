#!/usr/bin/env python3
"""Compare actual isolated live workers with per-PID VRAM and host RSS."""
import argparse,json,os,socket,struct,subprocess,tempfile,time,threading,math
from pathlib import Path
import numpy as np
from dac44_child_trace import decode,encoder_reused
N=18432
HOP=4096
def distribution(values):
    values=sorted(values)
    return [round(values[math.ceil(len(values)*q)-1],3) for q in (.5,.95,.99,1)]
def memory(pid):
    gpu=subprocess.check_output(["nvidia-smi","--query-compute-apps=pid,used_memory","--format=csv,noheader,nounits","-i","0"],text=True,timeout=3)
    used=[int(v) for row in gpu.splitlines() for k,v in [row.split(",")] if int(k)==pid]
    stat=Path(f"/proc/{pid}/status").read_text().splitlines()
    rss=int(next(x.split()[1] for x in stat if x.startswith("VmRSS:")))/1024
    return (sum(used) if used else 0,rss)
def trial(helper,root,requests,mode,shared_comparison=False):
    with tempfile.TemporaryDirectory(prefix="dac44-arena-") as private,tempfile.TemporaryFile() as errors:
        env={**os.environ,"SOUND_DAC44_LIVE_CROP":"1","SOUND_DAC44_LIVE_ENCODER":"1","SOUND_DAC44_COMPACT_ARENA":str(int(mode or shared_comparison)),"SOUND_DAC44_SHARED_ARENA":str(int(mode and shared_comparison)),"SOUND_DAC44_CHILD_TRACE_DIR":private}
        a,b=socket.socketpair();a.settimeout(40)
        start=time.monotonic()
        p=subprocess.Popen([str(helper),str(root),"cuda"],stdin=b,stdout=subprocess.DEVNULL,stderr=errors,env=env);b.close()
        done=threading.Event();samples=[]
        def sample():
            while not done.is_set():
                try:samples.append(memory(p.pid))
                except (OSError,ValueError,StopIteration,subprocess.SubprocessError):pass
                done.wait(.25)
        monitor=threading.Thread(target=sample);monitor.start()
        def take(n):
            out=bytearray()
            while len(out)<n:
                part=a.recv(n-len(out))
                if not part:raise EOFError("worker closed")
                out.extend(part)
            return out
        times=[];outputs=[];ready=None
        try:
            for i,(pcm,quality) in enumerate(requests,1):
                t=time.monotonic()
                a.sendall(struct.pack("<7I",0x44414334,i,N,quality,0,4,100)+pcm.tobytes())
                assert struct.unpack("<4I",take(16))==(0x44414334,i,0,N)
                out=np.frombuffer(take(N*4),dtype="<f4").copy()
                ms=(time.monotonic()-t)*1000
                assert np.isfinite(out).all()
                if i==1:ready=time.monotonic()-start
                if i>20:times.append(ms);outputs.append(out)
            resident=memory(p.pid)
        finally:
            done.set();monitor.join();a.close()
            try:p.wait(timeout=10)
            except subprocess.TimeoutExpired:p.kill();p.wait()
        errors.seek(0);log=errors.read().decode(errors="replace")
        assert p.returncode==0,log
        label=("shared" if mode else "compact") if shared_comparison else ("compact" if mode else "default")
        assert f"DAC44_ARENA_MODE={label}" in log,log
        path=next(Path(private).glob("dac44-child-*.bin"))
        assert ("-shared-" in path.name)==(label=="shared")
        data=path.read_bytes()
        rows=decode(data);reused=encoder_reused(data)
        assert len(rows)==len(requests) and len(reused)==len(requests)-1 and samples and resident[0]>0
        return dict(mode=label,startup_first_reply_s=ready,steady_vram_mib=resident[0],steady_rss_mib=resident[1],sampled_peak_vram_mib=max(x[0] for x in samples),sampled_peak_rss_mib=max(x[1] for x in samples),transport_ms=distribution(times),encoder_ms=distribution([(rows[i][2]-rows[i][1])/1e6 for i in range(21,len(requests)+1)]),reuses=len(reused)),outputs
def main():
    p=argparse.ArgumentParser();p.add_argument("helper",type=Path);p.add_argument("root",type=Path);p.add_argument("speech",type=Path);p.add_argument("evidence",type=Path);p.add_argument("--shared",action="store_true",help="Compare existing compact arena vs shared compact arena");a=p.parse_args()
    n=N+99*HOP;stream=np.resize(np.fromfile(a.speech,dtype="<f4"),n)
    req=[(np.clip(stream[i*HOP:i*HOP+N],-1,1).astype("<f4"),100+50*(i%17)) for i in range(100)]
    trials=[];reference=None
    for mode in (False,True,True,False):
        free=int(subprocess.check_output(["nvidia-smi","--query-gpu=memory.free","--format=csv,noheader,nounits","-i","0"],text=True).strip())
        if free<4096:raise RuntimeError(f"GPU guard: {free} MiB free")
        metrics,out=trial(a.helper,a.root,req,mode,a.shared)
        if reference is None:reference=out
        unequal=sum(np.count_nonzero(x!=y) for x,y in zip(reference,out))
        metrics["unequal_pcm"]=int(unequal);trials.append(metrics)
        print(json.dumps(metrics),flush=True)
        a.evidence.write_text(json.dumps(trials,indent=2)+"\n")
        assert not unequal,"PCM changed"
if __name__=="__main__":main()
