"""Experimental precision recipe for the known split NSF decoder export."""
import copy
import numpy as np
import onnx
from onnxruntime.transformers.float16 import convert_float_to_float16
from onnxruntime.transformers.onnx_model import OnnxModel

BOUNDARY='/dec/Transpose_output_0'

def closure(model,outputs,stop=()):
    producer={o:n for n in model.graph.node for o in n.output if o}
    seen=set();needed=set()
    def visit(t):
        if not t or t in needed:return
        needed.add(t)
        if t not in stop and t in producer:
            n=producer[t];seen.add(n.name)
            for i in n.input:visit(i)
    for t in outputs:visit(t)
    return [n for n in model.graph.node if n.name in seen],needed

def candidate(original):
    # This recipe deliberately refuses unfamiliar exports; not a universal converter.
    nodes=original.graph.node
    names=[n.name for n in nodes]
    if len(set(names))!=len(names) or not all(names) or any(n.attribute and any(a.type in (onnx.AttributeProto.GRAPH,onnx.AttributeProto.GRAPHS) for a in n.attribute) for n in nodes):
        raise ValueError('Expected a flat named decoder graph')
    if [v.name for v in original.graph.input]!=['z','nsff0','sid']:
        raise ValueError('Unexpected decoder inputs')
    front,used=closure(original,[BOUNDARY])
    if not front or not any(n.op_type=='Sin' for n in front) or not all(n in front for n in nodes if n.op_type.startswith('Random')):
        raise ValueError('Unrecognized source boundary')
    half=convert_float_to_float16(copy.deepcopy(original),keep_io_types=True)
    tail,needed=closure(half,[v.name for v in half.graph.output],{BOUNDARY})
    if BOUNDARY not in needed or not tail:
        raise ValueError('Missing half-precision consumer')
    inputs={v.name for v in original.graph.input}
    def rename(t):return t if not t or t in inputs else 'fp32_source/'+t
    new=[]
    for n in front:
        n=copy.deepcopy(n);n.name='fp32_source/'+n.name
        for k,t in enumerate(n.input):n.input[k]=rename(t)
        for k,t in enumerate(n.output):n.output[k]=rename(t)
        new.append(n)
    new.append(onnx.helper.make_node('Cast',[rename(BOUNDARY)],[BOUNDARY],name='source_to_half',to=onnx.TensorProto.FLOAT16))
    inits=[]
    for t in original.graph.initializer:
        if t.name in used:
            t=copy.deepcopy(t);t.name=rename(t.name);inits.append(t)
    inits.extend(t for t in half.graph.initializer if t.name in needed)
    del half.graph.node[:];half.graph.node.extend(new+tail)
    del half.graph.initializer[:];half.graph.initializer.extend(inits)
    del half.graph.value_info[:]
    OnnxModel(half).topological_sort()
    onnx.checker.check_model(half)
    return half

def compare(a,b):
    if a.shape!=b.shape or not np.isfinite(a).all() or not np.isfinite(b).all():
        return {'pass':False}
    relative=float(np.linalg.norm(a-b)/max(np.linalg.norm(a),1e-12))
    peak=float(np.max(np.abs(a-b)))
    # Candidate engineering gate, not a perceptual equivalence claim.
    return {'relative_l2':relative,'max_abs':peak,'pass':relative<=.02 and peak<=.02}
