#!/usr/bin/env python3
"""Trusted local voice checkpoint qualification; no runtime integration."""
import argparse, hashlib, json, resource, subprocess, time
from pathlib import Path

def parse(text):
    config=None; tensors={}; count=None
    for line in text.splitlines():
        if line.startswith('CONFIG '):
            if config is not None:raise ValueError('duplicate config')
            config=json.loads(line[7:])
        elif line.startswith('TENSOR '):
            _,name,dtype,shape,digest=line.split()
            if name in tensors or dtype not in ('f16','f32') or len(digest)!=64 or any(c not in '0123456789abcdef' for c in digest) or any(int(x)<=0 for x in shape.split(',')):raise ValueError('invalid tensor record')
            tensors[name]=(dtype,[int(x) for x in shape.split(',')],digest)
        elif line.startswith('MOBILE_RVC_CHECKPOINT_PROBE '):
            if count is not None:raise ValueError('duplicate completion marker')
            count=int(line.split()[1])
        else:raise ValueError('unexpected output')
    if config is None or not tensors or count!=len(tensors):raise ValueError('incomplete probe')
    return config,tensors

def limits():
    resource.setrlimit(resource.RLIMIT_AS,(2*1024**3,)*2)
    resource.setrlimit(resource.RLIMIT_CPU,(15,15))
    resource.setrlimit(resource.RLIMIT_CORE,(0,0))

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--probe',type=Path,required=True)
    p.add_argument('checkpoints',nargs='+',type=Path)
    a=p.parse_args()
    import torch
    torch.set_num_threads(2)
    results=[]
    for path in a.checkpoints:
        if not path.is_file() or not 0<path.stat().st_size<=512*1024**2:raise ValueError('checkpoint size')
        start=time.perf_counter()
        out=subprocess.run([str(a.probe.resolve()),str(path.resolve())],check=True,capture_output=True,text=True,timeout=30,preexec_fn=limits)
        native=(time.perf_counter()-start)*1000
        cfg,tensors=parse(out.stdout)
        start=time.perf_counter()
        c=torch.load(path,map_location='cpu',weights_only=True)
        ref={}
        for k,v in c['weight'].items():
            assert v.dtype in (torch.float16,torch.float32)
            ref[k]=('f16' if v.dtype==torch.float16 else 'f32',list(v.shape),hashlib.sha256(v.detach().float().contiguous().numpy().tobytes()).hexdigest())
        python=(time.perf_counter()-start)*1000
        different=sorted(k for k in tensors.keys()|ref.keys() if tensors.get(k)!=ref.get(k))
        ok=cfg==list(c['config']) and not different
        result=dict(name=path.parent.name,tensors=len(ref),config_match=cfg==list(c['config']),mismatches=different,native_ms=native,torch_ms=python,passed=ok)
        print(json.dumps(result),flush=True)
        results.append(result)
    return 0 if all(r['passed'] for r in results) else 1

if __name__=='__main__':raise SystemExit(main())
