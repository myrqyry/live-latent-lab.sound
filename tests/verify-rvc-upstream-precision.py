import numpy as np
from rvc_upstream_precision import compare_outputs
a=np.ones((1,192,120),dtype='f')
m=np.ones((1,1,120),dtype='f')
assert compare_outputs([a,m],[a.copy(),m.copy()])['pass']
assert not compare_outputs([a,m],[a.copy(),m*.99])['pass']
assert not compare_outputs([a,m],[a*1.1,m])['pass']
assert not compare_outputs([a,m],[a[:,:,:1],m])['pass']
assert not compare_outputs([a],[a*np.nan])['pass']
assert not compare_outputs([a,m],[a])['pass']
assert not compare_outputs([a],[a.astype('float16')])['pass']
print('RVC_UPSTREAM_PRECISION PASS')
from rvc_upstream_precision import linear_islands
import onnx
from onnx import helper as h, TensorProto as T, numpy_helper
g=h.make_graph([h.make_node('MatMul',['x','w'],['z'],name='matmul'),h.make_node('Identity',['z'],['y'],name='keep')],'test',
               [h.make_tensor_value_info('x',T.FLOAT,[1,2])],[h.make_tensor_value_info('y',T.FLOAT,[1,2])],
               [numpy_helper.from_array(np.eye(2,dtype='f'),'w')])
m=h.make_model(g,opset_imports=[h.make_opsetid('',17)])
q,count=linear_islands(m)
assert count==1
onnx.checker.check_model(q)
assert q.graph.output[0].type.tensor_type.elem_type==T.FLOAT
assert [n.op_type for n in q.graph.node]==['Cast','MatMul','Cast','Identity']
assert q.graph.node[-1].input[0]=='z'
assert any(t.data_type==T.FLOAT16 for t in q.graph.initializer)
assert m.graph.initializer[0].data_type==T.FLOAT
print('RVC_LINEAR_ISLANDS PASS')
g.input.append(h.make_tensor_value_info('w',T.FLOAT,[2,2]))
override=h.make_model(g,opset_imports=[h.make_opsetid('',17)])
q,count=linear_islands(override)
assert count==1
assert any(n.op_type=='Cast' and n.input[0]=='w' for n in q.graph.node)
assert any(t.name=='w' and t.data_type==T.FLOAT for t in q.graph.initializer)
print('RVC_OVERRIDABLE_WEIGHT PASS')
