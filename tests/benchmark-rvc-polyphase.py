#!/usr/bin/env python3
"""CUDA-only screen of polyphase decoder; not a production qualification report."""
import argparse,copy,json,statistics,time,hashlib
from pathlib import Path
import numpy as np
import onnx
import onnxruntime as ort
from rvc_polyphase import rewrite
from rvc_decoder_precision import compare
p=argparse.ArgumentParser()
p.add_argument('--decoder',type=Path,required=True);p.add_argument('--output',type=Path,required=True)
a=p.parse_args()
assert 0<a.decoder.stat().st_size<=512*1024**2
a.output.mkdir()
raw=a.decoder.read_bytes();m=onnx.load_model_from_string(raw)
if any(t.data_location==onnx.TensorProto.EXTERNAL for t in m.graph.initializer):raise ValueError('External data unsupported')
q,count=rewrite(m);assert count==4
onnx.save(q,a.output/'polyphase-unseeded.onnx')
def seeded(m):
    m=copy.deepcopy(m)
    for n in m.graph.node:
        if n.op_type.startswith('Random'):
            attrs=[x for x in n.attribute if x.name!='seed'];del n.attribute[:];n.attribute.extend(attrs+[onnx.helper.make_attribute('seed',42.)])
    return m
rng=np.random.default_rng(42)
f0=[np.full(29,f,'f') for f in (0,110,220,440,880)]+[np.linspace(80,600,29,dtype='f'),np.where(np.arange(29)%3==0,0,220).astype('f'),np.linspace(440,110,29,dtype='f')]
feeds=[dict(z=rng.normal(0,.6,(1,192,29)).astype('f'),nsff0=f[None],sid=np.zeros(1,np.int64)) for f in f0]
heavy={'Conv','ConvTranspose','MatMul','Gemm','FusedConv','FusedConvTranspose','FusedMatMul'}
def run(model,name):
    so=ort.SessionOptions();so.intra_op_num_threads=2;so.inter_op_num_threads=1
    so.add_free_dimension_override_by_name('batch',1);so.add_free_dimension_override_by_name('time',29)
    so.enable_profiling=True;so.profile_file_prefix=str(a.output/name)
    s=ort.InferenceSession(seeded(model).SerializeToString(),so,providers=[('CUDAExecutionProvider',{'cudnn_conv_algo_search':'HEURISTIC','arena_extend_strategy':'kSameAsRequested'})])
    s.disable_fallback()
    if s.get_providers()[0]!='CUDAExecutionProvider':raise RuntimeError('CUDA unavailable')
    outputs=[s.run(None,f)[0] for f in feeds]
    times=[]
    for i in range(40):
        t=time.perf_counter();s.run(None,feeds[i%len(feeds)]);times.append((time.perf_counter()-t)*1000)
    counts={k:0 for k in ('CPUExecutionProvider','CUDAExecutionProvider')}
    for e in json.loads(Path(s.end_profiling()).read_text()):
        v=e.get('args',{})
        if v.get('op_name') in heavy and v.get('provider') in counts:counts[v['provider']]+=1
    return outputs,dict(median_ms=statistics.median(times),max_ms=max(times),heavy=counts)
r,rs=run(m,'reference');v,vs=run(q,'polyphase');rr,rrs=run(m,'reference-repeat')
cases=[compare(x,y) for x,y in zip(r,v)]
report=dict(source_sha256=hashlib.sha256(raw).hexdigest(),candidate_sha256=hashlib.sha256((a.output/'polyphase-unseeded.onnx').read_bytes()).hexdigest(),source_bytes=len(raw),candidate_bytes=(a.output/'polyphase-unseeded.onnx').stat().st_size,rewritten=count,reference=rs,reference_repeat=rrs,polyphase=vs,cases=cases,reference_exact=all(np.array_equal(x,y) for x,y in zip(r,rr)))
report['pass']=report['reference_exact'] and all(c['pass'] for c in cases) and all(s['heavy']['CUDAExecutionProvider'] and not s['heavy']['CPUExecutionProvider'] for s in (rs,rrs,vs))
(a.output/'screen.json').write_text(json.dumps(report,indent=2)+'\n')
print(json.dumps(report),flush=True)
raise SystemExit(0 if report['pass'] else 1)
