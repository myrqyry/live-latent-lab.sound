"""Qualification metrics for candidate FP16 ContentVec/encoder graphs."""
import numpy as np

def compare_outputs(reference,candidate):
    if not reference or len(reference)!=len(candidate):
        return {'pass':False}
    a,b=reference[0],candidate[0]
    if a.shape!=b.shape or a.dtype!=b.dtype or not np.isfinite(a).all() or not np.isfinite(b).all():
        return {'pass':False}
    a,b=a.astype('float64'),b.astype('float64')
    rel=float(np.linalg.norm(a-b)/max(np.linalg.norm(a),1e-12))
    peak=float(np.max(np.abs(a-b)))
    auxiliary=all(x.dtype==y.dtype and np.array_equal(x,y) for x,y in zip(reference[1:],candidate[1:]))
    # Feature-space screening thresholds, not an audible parity criterion.
    return {'relative_l2':rel,'max_abs':peak,'auxiliary_exact':auxiliary,
            'pass':rel<=.02 and peak<=.1 and auxiliary}

def linear_islands(original):
    """Convert only float32 MatMul/Gemm with explicit float32 boundaries."""
    import copy
    import onnx
    from onnx import TensorProto as T,helper,numpy_helper
    inferred=onnx.shape_inference.infer_shapes(original)
    types={v.name:v.type.tensor_type.elem_type for v in list(inferred.graph.input)+list(inferred.graph.value_info)+list(inferred.graph.output)}
    graph_inputs={v.name for v in original.graph.input}
    initializers={t.name:t for t in original.graph.initializer if t.name not in graph_inputs}
    types.update({k:t.data_type for k,t in initializers.items()})
    out=copy.deepcopy(original)
    names=set(types)|{t for n in out.graph.node for t in list(n.input)+list(n.output)}|{n.name for n in out.graph.node}
    def fresh():
        n=len(names)
        while 'rvc_fp16_'+str(n) in names:n+=1
        s='rvc_fp16_'+str(n);names.add(s);return s
    new=[];converted=0;half_weights={}
    for node in out.graph.node:
        if node.domain not in ('','ai.onnx') or node.op_type not in ('MatMul','Gemm') or len(node.output)!=1 or not all(types.get(t)==T.FLOAT for t in list(node.input)+list(node.output) if t):
            new.append(copy.deepcopy(node));continue
        n=copy.deepcopy(node);old=n.output[0]
        for k,t in enumerate(n.input):
            if not t:continue
            if t in initializers:
                if t not in half_weights:
                    v=numpy_helper.to_array(initializers[t])
                    if not np.isfinite(v).all() or np.max(np.abs(v))>65504:raise ValueError('FP16 initializer range')
                    half_weights[t]=fresh()
                    out.graph.initializer.append(numpy_helper.from_array(v.astype('float16'),half_weights[t]))
                n.input[k]=half_weights[t]
            else:
                h=fresh();new.append(helper.make_node('Cast',[t],[h],name=fresh(),to=T.FLOAT16));n.input[k]=h
        h=fresh();n.output[0]=h;new.append(n)
        new.append(helper.make_node('Cast',[h],[old],name=fresh(),to=T.FLOAT))
        converted+=1
    del out.graph.node[:];out.graph.node.extend(new)
    used={t for n in out.graph.node for t in n.input}|{v.name for v in list(out.graph.input)+list(out.graph.output)}
    kept=[copy.deepcopy(t) for t in out.graph.initializer if t.name in used]
    del out.graph.initializer[:];out.graph.initializer.extend(kept)
    onnx.checker.check_model(out)
    return out,converted
