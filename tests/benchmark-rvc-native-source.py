#!/usr/bin/env python3
"""Compare C++ NSF source to the actual ONNX boundary with identical noise."""
import argparse,copy,ctypes,json,statistics,time
from pathlib import Path
import numpy as np
import onnx
from onnx import helper as h,TensorProto as T,numpy_helper as nh
import onnxruntime as ort
from rvc_decoder_precision import closure,BOUNDARY
p=argparse.ArgumentParser()
p.add_argument('--decoder',type=Path,required=True);p.add_argument('--rate',type=int,choices=[32000,40000,48000],required=True);p.add_argument('--library',type=Path,required=True)
p.add_argument('--cuda',action='store_true')
p.add_argument('--waveform',action='store_true',help='Compare identical CUDA tail with reference and native source')
a=p.parse_args()
lib=ctypes.CDLL(str(a.library.resolve()))
fptr=np.ctypeslib.ndpointer(dtype=np.float32,flags='C_CONTIGUOUS')
lib.rvc_generate.argtypes=[fptr,ctypes.c_size_t,ctypes.c_int,ctypes.c_float,ctypes.c_float,fptr,ctypes.c_size_t,fptr];lib.rvc_generate.restype=ctypes.c_int
m=onnx.load(a.decoder);nodes,used=closure(m,[BOUNDARY])
assert len(nodes)==358
init={i.name:nh.to_array(i) for i in m.graph.initializer if i.name in used}
assert set(init)=={'net_g.dec.m_source.l_linear.bias','onnx::MatMul_979'}
w=float(init['onnx::MatMul_979'].item());b=float(init['net_g.dec.m_source.l_linear.bias'].item())
noise=next(n.output[0] for n in nodes if n.op_type=='RandomNormalLike')
n=a.rate//100*29
g=h.make_graph([copy.deepcopy(x) for x in nodes],'source',[h.make_tensor_value_info('nsff0',T.FLOAT,[1,29])],[h.make_tensor_value_info(BOUNDARY,T.FLOAT,[1,1,n]),h.make_tensor_value_info(noise,T.FLOAT,[1,n,1])],[copy.deepcopy(i) for i in m.graph.initializer if i.name in used])
# Seed diagnostic copies only; the native algorithm consumes the exact sampled noise.
for node in g.node:
    if node.op_type.startswith('Random'):
        attrs=[x for x in node.attribute if x.name!='seed']
        del node.attribute[:];node.attribute.extend(attrs+[h.make_attribute('seed',42.)])
q=h.make_model(g,opset_imports=list(m.opset_import),ir_version=m.ir_version)
onnx.checker.check_model(q)
so=ort.SessionOptions();so.intra_op_num_threads=2;so.inter_op_num_threads=1
providers=[('CUDAExecutionProvider',{'cudnn_conv_algo_search':'HEURISTIC','arena_extend_strategy':'kSameAsRequested'})] if a.cuda else ['CPUExecutionProvider']
s=ort.InferenceSession(q.SerializeToString(),so,providers=providers)
s.disable_fallback()
if a.cuda and s.get_providers()[0]!='CUDAExecutionProvider':raise RuntimeError('CUDA unavailable')
cases=[];ctimes=[];otimes=[];wave_cases=[]
if a.waveform:
    if not a.cuda:raise ValueError('Waveform test requires CUDA')
    tail,needed=closure(m,[v.name for v in m.graph.output],{BOUNDARY})
    assert BOUNDARY in needed and not any(x.op_type.startswith('Random') for x in tail)
    tg=h.make_graph(tail,'tail',[copy.deepcopy(v) for v in m.graph.input if v.name in needed]+[h.make_tensor_value_info(BOUNDARY,T.FLOAT,[1,1,n])],list(m.graph.output),[i for i in m.graph.initializer if i.name in needed])
    tm=h.make_model(tg,opset_imports=list(m.opset_import),ir_version=m.ir_version)
    onnx.checker.check_model(tm)
    ts=ort.InferenceSession(tm.SerializeToString(),so,providers=providers);ts.disable_fallback()
    if ts.get_providers()[0]!='CUDAExecutionProvider':raise RuntimeError('CUDA tail unavailable')
    rng=np.random.default_rng(42)
    from rvc_decoder_precision import compare
feeds=[np.full(29,f,'f') for f in (0,110,220,440,880)]+[np.linspace(80,600,29,dtype='f'),np.where(np.arange(29)%3==0,0,220).astype('f'),np.linspace(440,110,29,dtype='f')]
out=np.empty(n,'f')
def native(f,z):
    assert lib.rvc_generate(f,29,a.rate,w,b,z,n,out)==1
for f in feeds:
    y,z=s.run(None,{'nsff0':f[None]});z=np.ascontiguousarray(z.reshape(-1))
    native(f,z)
    delta=y.reshape(-1)-out
    cases.append(dict(relative=float(np.linalg.norm(delta)/max(np.linalg.norm(y),1e-12)),peak=float(np.max(np.abs(delta)))))
    if a.waveform:
        common=dict(z=rng.normal(0,.6,(1,192,29)).astype('f'),sid=np.zeros(1,np.int64))
        reference=ts.run(None,{**common,BOUNDARY:y})[0]
        candidate=ts.run(None,{**common,BOUNDARY:out.reshape(1,1,n)})[0]
        wave_cases.append(compare(reference,candidate))
for i in range(100):
    f=feeds[i%len(feeds)]
    start=time.perf_counter();y,z=s.run(None,{'nsff0':f[None]});otimes.append((time.perf_counter()-start)*1000)
    z=np.ascontiguousarray(z.reshape(-1))
    start=time.perf_counter();native(f,z);ctimes.append((time.perf_counter()-start)*1000)
result=dict(rate=a.rate,source_nodes=len(nodes),provider=s.get_providers()[0],source_ort_median_ms=statistics.median(otimes),native_median_ms=statistics.median(ctimes),cases=cases)
result['pass']=all(c['relative']<=.002 and c['peak']<=.002 for c in cases)
if a.waveform:
    result['wave_cases']=wave_cases;result['wave_pass']=all(c['pass'] for c in wave_cases)
    result['source_pass']=result['pass'];result['pass'] &= result['wave_pass']
print(json.dumps(result),flush=True)
raise SystemExit(0 if result['pass'] else 1)
