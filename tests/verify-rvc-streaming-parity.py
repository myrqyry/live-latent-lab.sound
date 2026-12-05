#!/usr/bin/env python3
"""Compare actual exported RVC graphs against their original checkpoint modules.
Decoder noise is stochastic; compare log-mel spectra, not exact samples.
"""
import argparse, importlib.util, json, sys
from pathlib import Path
import numpy as np
import torch
import onnxruntime as ort
import soundfile as sf
import librosa
from safetensors import safe_open
from safetensors.torch import load_file
from transformers import HubertConfig
p=argparse.ArgumentParser(description=__doc__)
for name in ('models','speech','upstream','contentvec','pitch','pitch-source','voice'):p.add_argument('--'+name,type=Path,required=True)
a=p.parse_args();sys.path[:0]=[str(a.upstream),str(a.upstream/'scripts')]
from infer.hubert import HubertModelWithFinalProj
import convert_rvc_to_onnx as rvc
spec=importlib.util.spec_from_file_location('rmvpe_local',a.pitch_source);rm=importlib.util.module_from_spec(spec);spec.loader.exec_module(rm)
spec=importlib.util.spec_from_file_location('stream',Path(__file__).with_name('verify-rvc-streaming-onnx.py'));stream=importlib.util.module_from_spec(spec);spec.loader.exec_module(stream)
torch.set_num_threads(4);torch.set_num_interop_threads(1);torch.manual_seed(42);rng=np.random.default_rng(42)
x,sr=sf.read(str(a.speech),dtype='float32');assert sr==16000 and x.ndim==1
opts=ort.SessionOptions();opts.intra_op_num_threads=2;opts.log_severity_level=3
sessions={}
def session(name):
 if name not in sessions:
  s=ort.InferenceSession(str(a.models/(name+'.onnx')),sess_options=opts,providers=['CPUExecutionProvider']);s.disable_fallback();assert s.get_providers()==['CPUExecutionProvider'];sessions[name]=s
 return sessions[name]
def compare(name,actual,reference,limit):
 assert actual.shape==reference.shape and np.isfinite(actual).all() and np.isfinite(reference).all()
 err=float(np.sqrt(np.mean((actual-reference)**2))/max(np.sqrt(np.mean(reference**2)),1e-8));print(name,'relative_rmse',err,flush=True);return {'name':name,'relative_rmse':err,'pass':err<=limit}
checks=[]
with safe_open(str(a.contentvec),framework='pt') as f:cfg=HubertConfig.from_dict(json.loads(f.metadata()['config']))
cfg._attn_implementation='eager';h=HubertModelWithFinalProj(cfg).eval();h.load_state_dict(load_file(str(a.contentvec)),strict=True)
pitch=rm.E2E(4,1,(2,2)).eval();pitch.load_state_dict(torch.load(a.pitch,map_location='cpu',weights_only=True),strict=True)
mel_basis=librosa.filters.mel(sr=16000,n_fft=1024,n_mels=128,fmin=30,fmax=8000,htk=True).astype(np.float32)
cpt=torch.load(a.voice,map_location='cpu',weights_only=True);assert cpt['version']=='v2' and cpt['f0']==1;cfg=list(cpt['config']);cfg[-3]=cpt['weight']['emb_g.weight'].shape[0];net=rvc.SYNTHESIZER_CLASS[('v2',1)](*cfg,is_half=False);del net.enc_q;net.load_state_dict(cpt['weight'],strict=True);net.eval();net.remove_weight_norm();rvc.patch_attention_for_onnx();enc=rvc.EncFlowWrapper(net).eval();dec=rvc.DecF0Wrapper(net).eval();rate=cfg[-1];zc=rate//100
with torch.no_grad():
 for n in (100,120,200):
  audio=np.resize(x,n*160).astype(np.float32);inp=audio[None];actual=session('hubert').run(None,{'input_values':inp})[0];ref=h(torch.from_numpy(inp),attention_mask=None,return_dict=True).last_hidden_state.numpy();checks.append(compare(f'contentvec-{n}',actual,ref,.005))
  m=np.log(np.maximum(mel_basis@np.abs(np.fft.rfft(np.lib.stride_tricks.sliding_window_view(np.pad(audio,(512,512),mode='reflect'),1024)[::160]*np.hanning(1025)[:-1],axis=1)).astype(np.float32).T,1e-5));m=np.pad(m,((0,0),(0,(-m.shape[-1])%32)),mode='reflect')[None].astype(np.float32)
  sal=session('rmvpe').run(None,{'mel':m})[0];refsal=pitch(torch.from_numpy(m)).numpy();checks.append(compare(f'rmvpe-{n}',sal,refsal,.005));f0=stream.decode_pitch(sal[0,:n]);ref_f0=stream.decode_pitch(refsal[0,:n]);voiced=ref_f0>0;assert voiced.any();checks.append({'name':f'voiced-f0-{n}','voiced_frames':int(voiced.sum()),'mean_hz_error':float(np.mean(np.abs(f0[voiced]-ref_f0[voiced]))),'pass':bool(np.array_equal(f0>0,voiced) and np.mean(np.abs(f0[voiced]-ref_f0[voiced]))<1)})
  phone=np.repeat(np.concatenate((actual,actual[:,-1:,:]),axis=1),2,axis=1)[:,:n].copy();feed={'phone':phone,'lengths':np.array([n],np.int64),'pitch':stream.pitch_bins(f0)[None],'sid':np.array([0],np.int64),'noise':rng.standard_normal((1,cfg[2],n),dtype=np.float32)}
  z=session('voice.enc').run(['z'],feed)[0];refz=enc(*(torch.from_numpy(v) for v in feed.values()))[0].numpy();checks.append(compare(f'encoder-flow-{n}',z,refz,.01))
  start,end,crop,count=stream.decoder_region(n,15,6,3,1,8);df={'z':np.ascontiguousarray(z[:,:,start:end]),'nsff0':f0[None,start:end].copy(),'sid':feed['sid']};y=session('voice.dec').run(None,df)[0].reshape(-1);yr=dec(*(torch.from_numpy(v) for v in df.values())).numpy().reshape(-1);assert len(y)==len(yr)==(end-start)*zc
  def spectrum(v):
   v=v[crop*zc:(crop+count)*zc];return np.log(np.maximum(librosa.feature.melspectrogram(y=v,sr=rate,n_fft=1024,hop_length=200,n_mels=64),1e-8)).mean(axis=1)
  sy,sr_=spectrum(y),spectrum(yr);corr=float(np.corrcoef(sy,sr_)[0,1]);checks.append({'name':f'decoder-spectrum-{n}','correlation':corr,'pass':bool(np.isfinite(y).all() and np.isfinite(yr).all() and corr>.95)})
report={'checks':checks,'pass':all(c['pass'] for c in checks)};print(json.dumps(report),flush=True);(a.models/'checkpoint-parity.json').write_text(json.dumps(report,indent=2));raise SystemExit(0 if report['pass'] else 1)
