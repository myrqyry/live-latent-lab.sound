"""Experimental Mobile RVC-inspired exact 1D transposed-conv factorization.

No native kernel or runtime dependency: pack output phases into one ONNX Conv,
then reshape/transpose to interleave. Restricted geometry, not a general converter.
"""
import copy
import numpy as np
import onnx
from onnx import helper as h,numpy_helper as nh

def rewrite(original):
    m=copy.deepcopy(original)
    if any(a.type in (onnx.AttributeProto.GRAPH,onnx.AttributeProto.GRAPHS) for n in m.graph.node for a in n.attribute):
        raise ValueError('Nested graphs unsupported')
    graph_inputs={v.name for v in m.graph.input}
    initial={i.name:i for i in m.graph.initializer if i.name not in graph_inputs}
    names={v.name for v in list(m.graph.input)+list(m.graph.output)+list(m.graph.initializer)+list(m.graph.value_info)}
    names|={v for n in m.graph.node for v in list(n.input)+list(n.output)+[n.name]}
    def fresh():
        k=len(names)
        while 'rvc_phase_'+str(k) in names:k+=1
        s='rvc_phase_'+str(k);names.add(s);return s
    def const(v):
        name=fresh();m.graph.initializer.append(nh.from_array(v,name));return name
    nodes=[];count=0
    for n in m.graph.node:
        if n.op_type!='ConvTranspose':
            nodes.append(copy.deepcopy(n));continue
        a={x.name:h.get_attribute_value(x) for x in n.attribute}
        if n.domain not in ('','ai.onnx') or len(n.input)!=3 or len(n.output)!=1 or any(v not in initial for v in n.input[1:]) or set(a)-{'strides','pads','kernel_shape','group','dilations','output_padding','auto_pad'}:
            raise ValueError('Unsupported ConvTranspose inputs/attributes')
        w,b=[nh.to_array(initial[v]) for v in n.input[1:]]
        if w.ndim!=3 or w.dtype not in (np.float32,np.float16) or b.dtype!=w.dtype or b.shape!=(w.shape[1],):
            raise ValueError('Unsupported weight geometry')
        ci,co,k=w.shape
        strides=a.get('strides',[1]);pads=a.get('pads',[0,0])
        if len(strides)!=1 or len(pads)!=2 or a.get('group',1)!=1 or a.get('dilations',[1])!=[1] or a.get('output_padding',[0])!=[0] or a.get('auto_pad',b'NOTSET')!=b'NOTSET' or a.get('kernel_shape',[k])!=[k]:
            raise ValueError('Unsupported ConvTranspose attributes')
        s=strides[0];p,p2=pads
        if not 1<=s<=32 or p<0 or p2<0 or k-p-p2!=s or not 1<=k<=64:
            raise ValueError('Expected exact integer upsampling geometry')
        lo=min(0,-((k-1-p)//s));hi=max(0,(s-1+p)//s)
        if co*s*ci*(hi-lo+1)*w.dtype.itemsize>128*1024**2:raise ValueError("Packed weight limit")
        packed=np.zeros((co*s,ci,hi-lo+1),dtype=w.dtype)
        for phase in range(s):
            for q in range(lo,hi+1):
                j=phase+p-q*s
                if 0<=j<k:packed[phase::s,:,q-lo]=w[:,:,j].T
        conv,reshape,transpose=[fresh() for _ in range(3)]
        # [N,C*S,T] -> [N,C,S,T] -> [N,C,T,S] -> [N,C,T*S]
        # 0 copies the dynamic batch dimension; -1 infers the dynamic length.
        nodes.extend([h.make_node('Conv',[n.input[0],const(packed),const(np.repeat(b,s))],[conv],name=fresh(),pads=[-lo,hi],strides=[1]),
                      h.make_node('Reshape',[conv,const(np.array([0,co,s,-1],np.int64))],[reshape],name=fresh()),
                      h.make_node('Transpose',[reshape],[transpose],name=fresh(),perm=[0,1,3,2]),
                      h.make_node('Reshape',[transpose,const(np.array([0,co,-1],np.int64))],list(n.output),name=fresh())])
        count+=1
    if not count:raise ValueError('No ConvTranspose nodes')
    del m.graph.node[:];m.graph.node.extend(nodes)
    used={v for n in nodes for v in n.input}|{v.name for v in list(m.graph.input)+list(m.graph.output)}
    kept=[copy.deepcopy(i) for i in m.graph.initializer if i.name in used]
    del m.graph.initializer[:];m.graph.initializer.extend(kept)
    del m.graph.value_info[:]
    onnx.checker.check_model(m)
    return m,count
