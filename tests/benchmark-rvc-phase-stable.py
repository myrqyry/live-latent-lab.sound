"""Diagnostic phase-error and CUDA decoder timing, not a precision qualification."""
import argparse,copy,hashlib,json,statistics,time
from pathlib import Path
import numpy as np
import onnx
import onnxruntime as ort
from onnx import helper as h,TensorProto as T
from rvc_phase_stable import stabilize
from rvc_decoder_precision import closure
p=argparse.ArgumentParser()
p.add_argument('--decoder',type=Path,required=True);p.add_argument('--output',type=Path,required=True);p.add_argument('--rate',type=int,choices=[32000,40000,48000],required=True)
a=p.parse_args();a.output.mkdir()
raw=a.decoder.read_bytes();m=onnx.load_model_from_string(raw)
if any(t.data_location==onnx.TensorProto.EXTERNAL for t in m.graph.initializer):raise ValueError('External data unsupported')
q=stabilize(m);onnx.save(q,a.output/'phase-stable-unseeded.onnx')
prefix=next(n.name[:-len('CumSum_1')] for n in m.graph.node if n.name in ('/dec/m_source/l_sin_gen/CumSum_1','fp32_source//dec/m_source/l_sin_gen/CumSum_1'))
phase=prefix+'CumSum_1_output_0';increments=prefix+'Add_8_output_0'
up=a.rate//100;length=29*up
def diagnostic(model):
    nodes,used=closure(model,[phase,increments])
    g=h.make_graph(nodes,'phase',[h.make_tensor_value_info('nsff0',T.FLOAT,[1,29])],[h.make_tensor_value_info(x,T.FLOAT,[1,length,1]) for x in (phase,increments)],[i for i in model.graph.initializer if i.name in used])
    return h.make_model(g,opset_imports=list(model.opset_import),ir_version=model.ir_version)
def seed(model):
    model=copy.deepcopy(model)
    for node in model.graph.node:
        if node.op_type.startswith('Random'):
            attrs=[x for x in node.attribute if x.name!='seed'];del node.attribute[:];node.attribute.extend(attrs+[h.make_attribute('seed',42.)])
    return model
providers=[('CUDAExecutionProvider',{'cudnn_conv_algo_search':'HEURISTIC','arena_extend_strategy':'kSameAsRequested'})]
def session(model,name):
    so=ort.SessionOptions();so.intra_op_num_threads=2;so.inter_op_num_threads=1
    so.add_free_dimension_override_by_name('batch',1);so.add_free_dimension_override_by_name('time',29)
    so.enable_profiling=True;so.profile_file_prefix=str(a.output/name)
    s=ort.InferenceSession(seed(model).SerializeToString(),so,providers=providers)
    s.disable_fallback()
    if s.get_providers()[0]!='CUDAExecutionProvider':raise RuntimeError('CUDA unavailable')
    return s
rng=np.random.default_rng(42)
pitches=[np.full(29,f,'f') for f in (0,110,220,440,880)]+[np.linspace(80,600,29,dtype='f'),np.where(np.arange(29)%3==0,0,220).astype('f'),np.linspace(440,110,29,dtype='f')]
feeds=[dict(z=rng.normal(0,.6,(1,192,29)).astype('f'),nsff0=f[None],sid=np.zeros(1,np.int64)) for f in pitches]
def wrapped(x):return (x+.5)%1-.5
phase_cases=[]
for name,model in [('original',m),('stable',q)]:
    s=session(diagnostic(model),name+'-phase')
    cases=[]
    for f in pitches:
        ph,inc=[v.reshape(-1) for v in s.run(None,{'nsff0':f[None]})]
        precise=np.cumsum(inc,dtype=np.float64)
        ideal=np.cumsum(np.repeat(f.astype('float64')/a.rate,up))
        cases.append(dict(against_precise=float(np.max(abs(wrapped(ph-precise)))),against_ideal=float(np.max(abs(wrapped(ph-ideal))))))
    s.end_profiling();del s
    phase_cases.append(cases)
heavy={'Conv','ConvTranspose','MatMul','Gemm','FusedConv','FusedConvTranspose','FusedMatMul'}
def run(model,name):
    s=session(model,name);outputs=[s.run(None,f)[0] for f in feeds];times=[]
    for i in range(40):
        t=time.perf_counter();s.run(None,feeds[i%len(feeds)]);times.append((time.perf_counter()-t)*1000)
    events=json.loads(Path(s.end_profiling()).read_text());counts={k:0 for k in ('CUDAExecutionProvider','CPUExecutionProvider')};phase_ops=set()
    for e in events:
        d=e.get('args',{})
        if d.get('op_name') in heavy and d.get('provider') in counts:counts[d['provider']]+=1
        if 'rvc_stable_phase/' in e.get('name','') and d.get('provider'):phase_ops.add((e['name'],d['provider']))
    return outputs,dict(median_ms=statistics.median(times),max_ms=max(times),heavy=counts,phase_ops=sorted(phase_ops))
r,rs=run(m,'original');v,vs=run(q,'stable');vv,vvs=run(q,'stable-repeat')
cases=[]
for x,y in zip(r,v):
    if x.shape!=y.shape or not np.isfinite(y).all():raise ValueError('Invalid output')
    cases.append(dict(relative_l2=float(np.linalg.norm(x-y)/max(np.linalg.norm(x),1e-12)),peak=float(np.max(abs(x-y)))))
report=dict(rate=a.rate,source_sha256=hashlib.sha256(raw).hexdigest(),candidate_sha256=hashlib.sha256((a.output/'phase-stable-unseeded.onnx').read_bytes()).hexdigest(),original=rs,stable=vs,repeat=vvs,phase_original=phase_cases[0],phase_stable=phase_cases[1],waveform_change=cases,seeded_stable_exact=all(np.array_equal(x,y) for x,y in zip(v,vv)))
report['screen_pass']=report['seeded_stable_exact'] and max(c['against_ideal'] for c in phase_cases[1])<.001 and all(s['heavy']['CUDAExecutionProvider']>0 and s['heavy']['CPUExecutionProvider']==0 for s in (rs,vs,vvs))
(a.output/'phase-screen.json').write_text(json.dumps(report,indent=2)+'\n')
print(json.dumps(report),flush=True)
raise SystemExit(0 if report['screen_pass'] else 1)
