#!/usr/bin/env python3
"""Local explicit-provider pitch qualification on rolling RVS1 context.
Synthetic labelled pitch is separate from agreement with RMVPE on real speech.
"""
import argparse, importlib.util, json, time
from pathlib import Path
import numpy as np
import onnxruntime as ort
import soundfile as sf

p=argparse.ArgumentParser(description=__doc__)
for name in ("models","candidates","speech","output"):p.add_argument("--"+name,type=Path,required=True)
p.add_argument("--provider",choices=("cpu","cuda"),required=True)
a=p.parse_args()
spec=importlib.util.spec_from_file_location("rvc",Path(__file__).with_name("verify-rvc-streaming-onnx.py"))
rvc=importlib.util.module_from_spec(spec);spec.loader.exec_module(rvc)
import librosa
rng=np.random.default_rng(71)
sr=16000
speech,rate=sf.read(a.speech,dtype="float32")
assert rate==sr and speech.ndim==1 and np.isfinite(speech).all()
mel=librosa.filters.mel(sr=sr,n_fft=1024,n_mels=128,fmin=30,fmax=8000,htk=True).astype(np.float32)
hann=np.hanning(1025)[:-1].astype(np.float32)
# Known steady harmonic pitches, silence, unvoiced noise and changing pitch.
f=np.concatenate([np.full(12000,h) for h in (0,82.4,110,175,220,330,440,0,98,196,392,0)])
t=np.arange(len(f))/sr
phase=2*np.pi*np.cumsum(f)/sr
x=sum(np.sin(k*phase)/k for k in range(1,6))*.14
x[f==0]=0
x[(t>=5.25)&(t<6)]=rng.normal(0,.015,np.count_nonzero((t>=5.25)&(t<6)))
x=x.astype(np.float32)
# Compare only centres at least 180 ms away from labelled boundaries.
truth=f[::160]
valid=np.ones(len(truth),dtype=bool)
for b in range(0,len(truth),75):valid[max(0,b-18):b+18]=False
def session(name,path):
 o=ort.SessionOptions();o.intra_op_num_threads=2;o.inter_op_num_threads=1
 o.add_session_config_entry("session.intra_op.allow_spinning","0")
 o.enable_profiling=True;o.profile_file_prefix=str(a.output.parent/(a.provider+"-"+name))
 ep="CUDAExecutionProvider" if a.provider=="cuda" else "CPUExecutionProvider"
 providers=[(ep,{"device_id":0,"cudnn_conv_algo_search":"HEURISTIC","arena_extend_strategy":"kSameAsRequested"})] if a.provider=="cuda" else [ep]
 s=ort.InferenceSession(str(path),sess_options=o,providers=providers);s.disable_fallback()
 assert s.get_providers()[0]==ep
 return s
def estimate(s,name,w):
 n=len(w)//160
 if name=="rmvpe":
  frames=np.lib.stride_tricks.sliding_window_view(np.pad(w,(512,512),mode="reflect"),1024)[::160]
  m=np.log(np.maximum(mel@np.abs(np.fft.rfft(frames*hann,axis=1)).astype("f").T,1e-5))
  m=np.pad(m,((0,0),(0,(-m.shape[1])%32)),mode="reflect")
  z=s.run(None,{"mel":np.ascontiguousarray(m[None],dtype="f")})[0][0,:n]
  assert z.shape==(n,360) and np.isfinite(z).all()
  return rvc.decode_pitch(z),0
 if name=="fcpe":
  z=s.run(None,{"audio":w[None,:,None]})[0][0,:,0]
  assert len(z)==n+1 and not np.isinf(z).any()
  invalid=int(np.isnan(z).sum())
  z=np.nan_to_num(z,nan=0.)[:n]
  assert np.isfinite(z).all() and (z>=0).all()
  return z,invalid
 pitch,conf=s.run(None,{"audio":w[None,:],"fmin":np.array(50,np.float32),"fmax":np.array(1100,np.float32)})
 pitch,conf=pitch[0],conf[0]
 assert len(pitch)==len(conf)==len(w)//256 and np.isfinite(pitch).all() and np.isfinite(conf).all()
 conf=np.where(np.max(np.abs(w[:len(conf)*256].reshape(-1,256)),axis=1)<1e-3,0,conf)
 # Resample only within contiguous voiced spans; no interpolation through unvoiced frames.
 pos=np.arange(n)*160/256
 lo=np.minimum(pos.astype(int),len(conf)-1);hi=np.minimum(lo+1,len(conf)-1)
 nearest=np.minimum(np.floor(pos+.5).astype(int),len(conf)-1)
 voiced=conf[nearest]>=.5
 z=np.where((conf[lo]>=.5)&(conf[hi]>=.5),pitch[lo]+(pitch[hi]-pitch[lo])*(pos-lo),pitch[nearest])
 return np.where(voiced,z,0).astype("f"),0
def stream(s,name,audio):
 history=np.zeros(19200,np.float32);cache=np.zeros(120,np.float32)
 result=np.zeros(len(audio)//160,np.float32);lat=[];nan=0
 # Read the decoder's nominal centre segment (60 ms right context).
 for i in range(len(audio)//2400):
  history[:-2400]=history[2400:];history[-2400:]=audio[i*2400:(i+1)*2400]
  start=time.perf_counter()
  z,bad=estimate(s,name,history if i==0 else history[-7680:]);nan+=bad
  cache=z if i==0 else rvc.update_pitch(cache,z,15)
  if i:lat.append((time.perf_counter()-start)*1000)
  end=(i+1)*15-6;begin=end-15
  if begin>=0:result[begin:end]=cache[99:114]
 return result,np.asarray(lat),nan
def score(y,ref,mask):
 v=(ref>0)&mask;u=(ref==0)&mask;both=v&(y>0)
 cents=np.abs(1200*np.log2(y[both]/ref[both]))
 return {"voiced_recall":float(np.mean(y[v]>0)),"unvoiced_false_positive":float(np.mean(y[u]>0)),
         "joint_within_50c":float(np.sum(cents<=50)/np.sum(v)),
         "median_cents_joint_voiced":float(np.median(cents)) if len(cents) else None,
         "gross_pitch_error_joint_voiced":float(np.mean(cents>100)) if len(cents) else None}
results={};ref=None
for name,path in [("rmvpe",a.models/"rmvpe.onnx"),("fcpe",a.candidates/"fcpe.onnx"),("swift",a.candidates/"swift.onnx")]:
 s=session(name,path)
 z,lat,invalid=stream(s,name,x)
 y,slat,sinvalid=stream(s,name,np.resize(speech,144000))
 if name=="rmvpe":ref=y.copy()
 mask=np.arange(len(y))<len(y)-21;mask[:21]=False
 vals=np.concatenate([lat,slat])
 stats={"model_bytes":path.stat().st_size,"p50_ms":float(np.median(vals)),"p99_ms":float(np.quantile(vals,.99)),"synthetic":score(z,truth,valid),"speech_agreement_with_rmvpe":score(y,ref,mask),"nan_frames":invalid+sinvalid}
 prof=Path(s.end_profiling())
 events=json.loads(prof.read_text());heavy={"Conv","ConvTranspose","MatMul","Gemm","GRU","LSTM","Attention","FusedMatMul","FusedConv","LayerNormalization"}
 stats["heavy_cpu"]=sorted({e.get("args",{}).get("op_name") for e in events if e.get("args",{}).get("provider")=="CPUExecutionProvider" and e.get("args",{}).get("op_name") in heavy})
 stats["heavy_cuda_calls"]=sum(e.get("args",{}).get("provider")=="CUDAExecutionProvider" and e.get("args",{}).get("op_name") in heavy for e in events)
 results[name]=stats
 print(name,json.dumps(stats),flush=True)
 del s
a.output.write_text(json.dumps({"provider":a.provider,"results":results},indent=2))
