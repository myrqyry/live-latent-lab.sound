#!/usr/bin/env python3
"""Explicit CPU-only offline audition using the streaming reference geometry.
Never a CUDA performance or OBS qualification. No fallback in the native worker.
"""
import argparse, importlib.util, json
from pathlib import Path
import numpy as np
import soundfile as sf
p=argparse.ArgumentParser(description=__doc__);p.add_argument('--models',type=Path,required=True);p.add_argument('--speech',type=Path,required=True);p.add_argument('--output',type=Path,required=True);p.add_argument('--blocks',type=int,default=30,choices=range(10,81));p.add_argument('--shift',type=int,default=0,choices=range(-24,25));a=p.parse_args()
if a.output.exists():raise FileExistsError(a.output)
spec=importlib.util.spec_from_file_location('rvc_stream',Path(__file__).with_name('verify-rvc-streaming-onnx.py'));m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)
x,sr=sf.read(str(a.speech),dtype='float32');assert sr==16000 and x.ndim==1 and len(x)>2400 and np.isfinite(x).all()
engine=m.Engine(a.models,15,120,reference_cpu=True);assert engine.rate==40000 and engine.channels==192;out=[]
# Prime with preceding silence, retain each exact 150 ms block after 60 ms startup context.
for i in range(a.blocks+1):
 chunk=x[(np.arange(2400)+i*2400)%len(x)];y,_=engine.run(chunk,a.shift);out.append(y)
y=np.concatenate(out)[2400:2400+a.blocks*6000];assert len(y)==a.blocks*6000 and np.isfinite(y).all()
rms=float(np.sqrt(np.mean(y*y)));peak=float(np.max(np.abs(y)));assert rms>.001 and peak<=1.5
sf.write(str(a.output),y,40000,subtype='FLOAT');print(json.dumps({'provider':'CPU reference only','samples':len(y),'rms':rms,'peak':peak,'seconds':len(y)/40000,'pitch_shift':a.shift}),flush=True)
