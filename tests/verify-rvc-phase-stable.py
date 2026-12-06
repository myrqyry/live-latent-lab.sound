import numpy as np
import onnx
from onnx import helper as h,TensorProto as T,numpy_helper as nh
import onnxruntime as ort
from rvc_phase_stable import stabilize
prefix='/dec/m_source/l_sin_gen/'
x=prefix+'Add_8_output_0'
y=prefix+'CumSum_1_output_0'
m=h.make_model(h.make_graph([h.make_node('CumSum',[x,'axis'],[y],name=prefix+'CumSum_1'),h.make_node('Mul',[y,'twopi'],['angle'],name=prefix+'Mul_15'),h.make_node('Sin',['angle'],['sine'],name=prefix+'Sin')],'phase-test',[h.make_tensor_value_info(x,T.FLOAT,[1,9280,1])],[h.make_tensor_value_info('sine',T.FLOAT,[1,9280,1])],[nh.from_array(np.array(1,np.int64),'axis'),nh.from_array(np.array(2*np.pi,np.float32),'twopi')]),opset_imports=[h.make_opsetid('',17)],ir_version=8)
q=stabilize(m)
assert m.graph.node[0].op_type=='CumSum'
v=np.tile(np.r_[np.full(320,-1,np.float32),np.full(640,220/32000,np.float32)],10)[:9280].reshape(1,9280,1)
ideal=np.sin(2*np.pi*np.cumsum(v.astype('float64'),axis=1))
so=ort.SessionOptions();so.intra_op_num_threads=1
r,c=[ort.InferenceSession(z.SerializeToString(),so,providers=['CPUExecutionProvider']).run(None,{x:v})[0] for z in (m,q)]
assert np.max(abs(c-ideal))<2e-6
assert np.max(abs(r-ideal))>.01
for bad in ('reverse','other'):
    t=onnx.ModelProto();t.CopyFrom(m)
    if bad=='reverse':t.graph.node[0].attribute.extend([h.make_attribute('reverse',1)])
    else:t.graph.node[0].name='other'
    try:stabilize(t)
    except ValueError:pass
    else:raise AssertionError('unsupported phase graph accepted')
print('RVC_PHASE_STABLE PASS',float(np.max(abs(r-ideal))),float(np.max(abs(c-ideal))))
