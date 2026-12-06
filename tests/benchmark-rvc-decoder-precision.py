#!/usr/bin/env python3
"""Local CUDA-only session comparison; diagnostic seed copies never replace production graphs."""
import argparse,copy,hashlib,json,statistics,time
from pathlib import Path
import numpy as np
import onnx
import onnxruntime as ort
from rvc_decoder_precision import candidate,compare
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--decoder',type=Path,required=True)
p.add_argument('--output',type=Path,required=True,help='new scratch directory')
a=p.parse_args()
assert a.decoder.is_file() and 0<a.decoder.stat().st_size<=512*1024**2
a.output.mkdir()
source_bytes=a.decoder.read_bytes()
source_sha=hashlib.sha256(source_bytes).hexdigest()
m=onnx.load_model_from_string(source_bytes)
del source_bytes
if any(t.data_location==onnx.TensorProto.EXTERNAL for t in m.graph.initializer):raise ValueError("External decoder data unsupported")
q=candidate(m)
onnx.save(q,a.output/'candidate-unseeded.onnx')
def seed(model):
    model=copy.deepcopy(model)
    for n in model.graph.node:
        if n.op_type.startswith('Random'):
            attrs=[x for x in n.attribute if x.name!='seed']
            del n.attribute[:];n.attribute.extend(attrs+[onnx.helper.make_attribute('seed',42.)])
    return model
for name,g in [('reference',m),('candidate',q)]:
    onnx.save(seed(g),a.output/(name+'.onnx'))
rng=np.random.default_rng(42)
pitches=[np.full(29,f,dtype='f') for f in (0,110,220,440)]
pitches.extend([np.linspace(80,600,29,dtype='f'),np.where(np.arange(29)%3==0,0,220).astype('f'),np.linspace(440,110,29,dtype='f'),np.full(29,880,dtype='f')])
inputs=[dict(z=rng.normal(0,.6,(1,192,29)).astype('f'),nsff0=f[None],sid=np.zeros(1,'int64')) for f in pitches]
def run(name):
    so=ort.SessionOptions();so.intra_op_num_threads=2;so.inter_op_num_threads=1
    so.add_free_dimension_override_by_name('batch',1);so.add_free_dimension_override_by_name('time',29)
    so.enable_profiling=True;so.profile_file_prefix=str(a.output/name)
    s=ort.InferenceSession(str(a.output/(name+'.onnx')),so,providers=[('CUDAExecutionProvider',{'cudnn_conv_algo_search':'HEURISTIC','arena_extend_strategy':'kSameAsRequested'})])
    s.disable_fallback()
    if s.get_providers()[0]!='CUDAExecutionProvider':raise RuntimeError('CUDA unavailable')
    outputs=[s.run(None,x)[0] for x in inputs];t=[]
    for k in range(40):
        start=time.perf_counter();s.run(None,inputs[k%len(inputs)]);t.append((time.perf_counter()-start)*1000)
    events=json.loads(Path(s.end_profiling()).read_text())
    heavy={'Conv','ConvTranspose','MatMul','Gemm','FusedConv','FusedConvTranspose','FusedMatMul'}
    counts={'CUDAExecutionProvider':0,'CPUExecutionProvider':0}
    for e in events:
        args=e.get('args',{})
        if args.get('op_name') in heavy and args.get('provider') in counts:counts[args['provider']]+=1
    return outputs,dict(median_ms=statistics.median(t),max_ms=max(t),heavy=counts)
ref,r=run('reference');repeat,_=run('reference');out,c=run('candidate')
cases=[compare(x,y) for x,y in zip(ref,out)]
repeated=all(np.array_equal(x,y) for x,y in zip(ref,repeat))
report=dict(schema='rvc-decoder-precision-v1',candidate_sha256=hashlib.sha256((a.output/'candidate-unseeded.onnx').read_bytes()).hexdigest(),ort_version=ort.__version__,source_sha256=source_sha,reference=r,candidate=c,seeded_reference_repeat_exact=repeated,cases=cases,
    candidate_bytes=(a.output/'candidate-unseeded.onnx').stat().st_size)
report['pass']=repeated and all(x['pass'] for x in cases) and all(x['heavy']['CUDAExecutionProvider']>0 and x['heavy']['CPUExecutionProvider']==0 for x in (r,c))
(a.output/'report.json').write_text(json.dumps(report,indent=2))
print(json.dumps(report),flush=True)
raise SystemExit(0 if report['pass'] else 1)
