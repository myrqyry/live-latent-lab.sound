#!/usr/bin/env python3
"""Investigate cumulative phase drift using the original FP32 source graph."""
import argparse,copy,json
from pathlib import Path
import numpy as np
import onnx
import onnxruntime as ort
from onnx import helper as h,TensorProto as T
from rvc_decoder_precision import closure
p=argparse.ArgumentParser()
p.add_argument('--decoder',type=Path,required=True)
p.add_argument('--rate',type=int,choices=[32000,40000,48000],required=True)
a=p.parse_args()
m=onnx.load(a.decoder)
prefix='/dec/m_source/l_sin_gen/'
names=[prefix+n+'_output_0' for n in ('Transpose_6','Add_8','CumSum_1','Sin')]
nodes,used=closure(m,names)
g=h.make_graph(nodes,'phase',[h.make_tensor_value_info('nsff0',T.FLOAT,[1,29])],[h.make_tensor_value_info(x,T.FLOAT,[1,29*(a.rate//100),1]) for x in names],[i for i in m.graph.initializer if i.name in used])
q=h.make_model(g,opset_imports=list(m.opset_import),ir_version=m.ir_version)
so=ort.SessionOptions();so.intra_op_num_threads=2;so.inter_op_num_threads=1
s=ort.InferenceSession(q.SerializeToString(),so,providers=['CPUExecutionProvider'])
f=np.where(np.arange(29)%3==0,0,220).astype('f')
uv,add,phase,sine=[x.reshape(-1) for x in s.run(None,{'nsff0':f[None]})]
up=a.rate//100
assert np.array_equal(uv,np.repeat(f>0,up))
# Separate accumulation drift from the source's phase-wrap design:
# the same actual graph increments, accumulated in FP64.
precise=np.cumsum(add,dtype=np.float64)
ideal=np.cumsum(np.repeat(f.astype('float64')/a.rate,up))
def wrapped(x):return (x+.5)%1-.5
print(json.dumps(dict(rate=a.rate,uv_mismatches=0,min_graph_phase=float(phase.min()),max_graph_phase=float(phase.max()),max_accumulation_error_cycles=float(np.max(np.abs(phase-precise))),max_precise_vs_ideal_wrapped_cycles=float(np.max(np.abs(wrapped(precise-ideal)))),max_graph_vs_ideal_wrapped_cycles=float(np.max(np.abs(wrapped(phase-ideal)))))),flush=True)
