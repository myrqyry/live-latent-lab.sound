"""Small graph checks; actual CUDA waveform gate is in the benchmark."""
import onnx
from onnx import helper as h, TensorProto as T
from rvc_decoder_precision import closure, compare
import numpy as np
g=h.make_graph([h.make_node('Identity',['x'],['a'],name='source'),h.make_node('Identity',['a'],['y'],name='tail')],'test',[h.make_tensor_value_info('x',T.FLOAT,[1])],[h.make_tensor_value_info('y',T.FLOAT,[1])])
m=h.make_model(g)
nodes,used=closure(m,['y'],{'a'})
assert [n.name for n in nodes]==['tail'] and used=={'y','a'}
nodes,used=closure(m,['a'])
assert [n.name for n in nodes]==['source'] and used=={'a','x'}
assert compare(np.ones(2),np.ones(2))['pass']
assert not compare(np.ones(2),np.zeros(2))['pass']
assert not compare(np.ones(2),np.array([float('nan'),1]))['pass']
print('RVC_DECODER_PRECISION PASS')
