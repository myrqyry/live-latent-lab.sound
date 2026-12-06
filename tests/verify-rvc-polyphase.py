"""CPU reference for exact phase ordering, edges and bias."""
import numpy as np
import onnx
from onnx import helper as h, numpy_helper as nh, TensorProto as T
import onnxruntime as ort
from rvc_polyphase import rewrite
rng=np.random.default_rng(7)
for stride,kernel,pad in [(10,16,3),(10,20,5),(8,16,4),(12,24,6),(2,4,1),(3,3,0)]:
    w=rng.normal(size=(3,4,kernel)).astype('f')
    b=rng.normal(size=4).astype('f')
    g=h.make_graph([h.make_node('ConvTranspose',['x','w','b'],['y'],name='ups',strides=[stride],pads=[pad,pad],kernel_shape=[kernel])],'test',[h.make_tensor_value_info('x',T.FLOAT,['batch',3,'time'])],[h.make_tensor_value_info('y',T.FLOAT,['batch',4,'out'])],[nh.from_array(w,'w'),nh.from_array(b,'b')])
    m=h.make_model(g,opset_imports=[h.make_opsetid('',17)],ir_version=8)
    q,count=rewrite(m)
    assert count==1 and not any(n.op_type=='ConvTranspose' for n in q.graph.node)
    assert m.graph.node[0].op_type=='ConvTranspose'
    so=ort.SessionOptions();so.intra_op_num_threads=1
    r,c=[ort.InferenceSession(x.SerializeToString(),so,providers=['CPUExecutionProvider']) for x in (m,q)]
    for t in (1,2,29):
        for x in (rng.normal(size=(2,3,t)).astype('f'),np.eye(3*t,dtype='f')[0].reshape(1,3,t)):
            a=r.run(None,{'x':x})[0];z=c.run(None,{'x':x})[0]
            assert a.shape==z.shape and np.allclose(a,z,rtol=1e-5,atol=2e-5),(stride,t,np.max(abs(a-z)))
    # A user-overridable initializer cannot be silently frozen by packing.
    override=onnx.ModelProto();override.CopyFrom(m)
    override.graph.input.extend([h.make_tensor_value_info('w',T.FLOAT,list(w.shape))])
    try:rewrite(override)
    except ValueError:pass
    else:raise AssertionError('overridable initializer accepted')
    m.graph.node[0].attribute.extend([h.make_attribute('output_padding',[1])])
    try:rewrite(m)
    except ValueError:pass
    else:raise AssertionError('unsupported geometry accepted')
print('RVC_POLYPHASE PASS 36 edge/random comparisons')
