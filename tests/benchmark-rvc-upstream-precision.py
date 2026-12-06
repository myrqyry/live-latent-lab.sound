#!/usr/bin/env python3
"""Screen local upstream FP16 candidates; never mutate pinned shared graphs."""
import argparse,copy,hashlib,json,statistics,time
from pathlib import Path
import numpy as np
import onnx
import onnxruntime as ort
import soundfile as sf
from onnxruntime.transformers.float16 import convert_float_to_float16
from onnxruntime.transformers.onnx_model import OnnxModel
from rvc_upstream_precision import compare_outputs,linear_islands
p=argparse.ArgumentParser(description=__doc__)
for name in ('models','speech','output'):p.add_argument('--'+name,type=Path,required=True)
p.add_argument('--islands-only',action='store_true')
a=p.parse_args()
a.output.mkdir()
speech,sr=sf.read(a.speech,dtype='float32')
if sr!=16000 or speech.ndim!=1 or not len(speech) or not np.isfinite(speech).all():raise ValueError('expected local mono 16kHz speech')
rng=np.random.default_rng(42)
feeds=[{'input_values':np.zeros((1,19200),'f')}]+[
    {'input_values':speech[(np.arange(19200)+i*2400)%len(speech)][None]} for i in range(5)]
feeds.append({'input_values':(rng.normal(0,.03,(1,19200))).astype('f')})
heavy={'Conv','ConvTranspose','MatMul','Gemm','FusedConv','FusedConvTranspose','FusedMatMul','Attention','MultiHeadAttention'}
def measure(path,feeds,tag,dims):
    so=ort.SessionOptions();so.intra_op_num_threads=2;so.inter_op_num_threads=1
    for k,v in dims.items():so.add_free_dimension_override_by_name(k,v)
    so.enable_profiling=True;so.profile_file_prefix=str(a.output/tag)
    s=ort.InferenceSession(str(path),so,providers=[('CUDAExecutionProvider',{'cudnn_conv_algo_search':'HEURISTIC','arena_extend_strategy':'kSameAsRequested'})])
    s.disable_fallback()
    if s.get_providers()[0]!='CUDAExecutionProvider':raise RuntimeError('CUDA unavailable')
    outputs=[s.run(None,f) for f in feeds]
    times=[]
    for k in range(40):
        t=time.perf_counter();s.run(None,feeds[k%len(feeds)]);times.append((time.perf_counter()-t)*1000)
    events=json.loads(Path(s.end_profiling()).read_text())
    counts={'CUDAExecutionProvider':0,'CPUExecutionProvider':0}
    for e in events:
        x=e.get('args',{})
        if x.get('op_name') in heavy and x.get('provider') in counts:counts[x['provider']]+=1
    return outputs,dict(median_ms=statistics.median(times),max_ms=max(times),heavy=counts)
report={}
for name,dims in [('hubert',{'samples':19200}),('voice.enc',{})]:
    path=a.models/(name+'.onnx')
    if not 0<path.stat().st_size<=512*1024**2:raise ValueError('graph size')
    model=onnx.load(path)
    if any(t.data_location==onnx.TensorProto.EXTERNAL for t in model.graph.initializer):raise ValueError('external graph data')
    ref,stats=measure(path,feeds,name+'-fp32',dims)
    result={'reference':stats,'source_sha256':hashlib.sha256(path.read_bytes()).hexdigest(),'candidates':{}}
    report[name]=result
    for variant,blocks in ([('islands',None)] if a.islands_only else [('fp16',None),('linear16',sorted({n.op_type for n in model.graph.node}-{'MatMul','Conv','Gemm','Add'}))]):
        try:
            count=None
            if variant=='islands':
                converted,count=linear_islands(model)
                if not count:raise ValueError('No eligible float32 matrix operators')
            else:
                converted=convert_float_to_float16(copy.deepcopy(model),keep_io_types=True,op_block_list=blocks)
                OnnxModel(converted).topological_sort();onnx.checker.check_model(converted)
            target=a.output/(name+'-'+variant+'.onnx');onnx.save(converted,target)
            out,ms=measure(target,feeds,name+'-'+variant,dims)
            cases=[compare_outputs(x,y) for x,y in zip(ref,out)]
            ms['cases']=cases;ms['bytes']=target.stat().st_size;ms['converted_nodes']=count;ms['sha256']=hashlib.sha256(target.read_bytes()).hexdigest()
            ms['pass']=all(x['pass'] for x in cases) and all(x['heavy']['CUDAExecutionProvider']>0 and not x['heavy']['CPUExecutionProvider'] for x in (stats,ms))
            result['candidates'][variant]=ms
        except Exception as error:
            result['candidates'][variant]={'pass':False,'error':str(error)}
        print(name,variant,json.dumps(result['candidates'][variant]),flush=True)
    if name=='hubert':
        # Use real reference features for encoder inputs, identical across precision candidates.
        feeds=[dict(phone=np.repeat(y[0],2,axis=1)[:,np.minimum(np.arange(120),117),:],
                    lengths=np.array([120],np.int64),pitch=np.full((1,120),[1,80,150,220,255,100,1][i],np.int64),
                    sid=np.array([0],np.int64),noise=rng.normal(0,1,(1,192,120)).astype('f')) for i,y in enumerate(ref)]
    (a.output/'report.json').write_text(json.dumps(report,indent=2)+'\n')
print('RVC_UPSTREAM_SCREEN_COMPLETE',flush=True)
