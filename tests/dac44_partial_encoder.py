"""Pinned DAC44 experiment: cache stride-64 backbone activations, not codes."""
import argparse
import hashlib
import json
from pathlib import Path
import onnx
from onnx import helper as h, TensorProto as T, numpy_helper
import numpy as np
SOURCE="d81082939351ed88323c4943fe51b221a72087e0da4eb03263e3f5d12a3d890d"
CUT="/encoder/block.3/res_unit1/snake1/Reshape_output_0"
def ceildiv(a,b):return -(-a//b)
def plan(n,shift,stride,lo,hi):
    if not 0<shift<n or stride<=0 or n%stride or shift%stride or not lo<=0<=hi:
        raise ValueError("invalid geometry")
    a=ceildiv(-lo,stride);b=(n-1-hi)//stride-shift//stride+1
    if not 0<a<b<n//stride:raise ValueError("no usable interior")
    left=ceildiv((a-1)*stride+hi+1,stride)*stride
    right=(b*stride+lo)//stride*stride
    if not 0<left<=n or not 0<=right<n:raise ValueError("invalid crop")
    return dict(reuse=[a,b],previous=[a+shift//stride,b+shift//stride],
                left_pcm=[0,left],right_pcm=[right,n],right_local=[b-right//stride,(n-right)//stride])
def make_models(source):
    with source.open("rb") as f:
        if hashlib.file_digest(f,"sha256").hexdigest()!=SOURCE:raise ValueError("unqualified source graph")
    m=onnx.load(source);onnx.checker.check_model(m)
    inferred=onnx.shape_inference.infer_shapes(m)
    e=onnx.utils.Extractor(inferred)
    prefix=e.extract_model(["input_values"],[CUT]);tail=e.extract_model([CUT],["audio_codes"])
    p=plan(18432,4096,64,-469,532)
    seed=onnx.ModelProto();seed.CopyFrom(m)
    seed.graph.output.append(h.make_tensor_value_info(CUT,T.FLOAT,[1,512,288]))
    # Preserve original graph for seed. Do not specialize its kernel geometry.
    nodes=[];init={}
    def add_init(t):
        if t.name in init and init[t.name]!=t:raise ValueError("conflicting weight")
        init[t.name]=t
    for t in list(prefix.graph.initializer)+list(tail.graph.initializer):add_init(t)
    def slice_(x,a,b,name):
        for suffix,v in (("a",a),("b",b),("axis",2)):
            add_init(numpy_helper.from_array(np.array([v],dtype=np.int64),name+"_"+suffix))
        nodes.append(h.make_node("Slice",[x,name+"_a",name+"_b",name+"_axis"],[name]))
        return name
    def branch(label,pcm_range,out_range):
        pcm=slice_("input_values",*pcm_range,label+"_pcm")
        names={"input_values":pcm}
        def rename(x):return x if x in init else names.setdefault(x,label+x)
        for node in prefix.graph.node:
            n=onnx.NodeProto();n.CopyFrom(node)
            n.name=label+node.name
            del n.input[:];n.input.extend(rename(x) if x else "" for x in node.input)
            del n.output[:];n.output.extend(rename(x) for x in node.output)
            nodes.append(n)
        return slice_(names[CUT],*out_range,label+"_valid")
    left=branch("left_",p["left_pcm"],[0,p["reuse"][0]])
    middle=slice_("previous_features",*p["previous"],"middle_valid")
    right=branch("right_",p["right_pcm"],p["right_local"])
    nodes.append(h.make_node("Concat",[left,middle,right],[CUT],axis=2))
    nodes.extend(tail.graph.node)
    g=h.make_graph(nodes,"dac44-partial-encoder",
        [h.make_tensor_value_info("input_values",T.FLOAT,[1,1,18432]),h.make_tensor_value_info("previous_features",T.FLOAT,[1,512,288])],
        [h.make_tensor_value_info("audio_codes",T.INT64,[1,9,36]),h.make_tensor_value_info(CUT,T.FLOAT,[1,512,288])],
        list(init.values()))
    partial=h.make_model(g,opset_imports=list(m.opset_import),ir_version=m.ir_version)
    onnx.checker.check_model(seed);onnx.checker.check_model(partial)
    return seed,partial,p
if __name__=="__main__":
    a=argparse.ArgumentParser(description=__doc__);a.add_argument("source",type=Path);a.add_argument("directory",type=Path);a=a.parse_args()
    seed,partial,p=make_models(a.source);a.directory.mkdir(parents=True,exist_ok=True)
    onnx.save(seed,a.directory/"encoder-seed.onnx")
    onnx.save(partial,a.directory/"encoder-partial.onnx")
    (a.directory/"plan.json").write_text(json.dumps(p,indent=2))
    print(json.dumps(p))
