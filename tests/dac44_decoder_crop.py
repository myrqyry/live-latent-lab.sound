"""Research-only finite receptive-field specialization of the DAC44 decoder.
All intervals are half-open in original tensor coordinates. Reject unknown
operators and temporal broadcasting rather than assuming locality.
"""
import argparse
import collections
import json
from pathlib import Path
import onnx
from onnx import helper as h, numpy_helper
import numpy as np

POINTWISE={"Add","Mul","Sin","Pow","Tanh"}
def ceildiv(a,b):return -(-a//b)
def specialize(model,frames,start,stop):
    g=model.graph
    if len(g.input)!=1 or len(g.output)!=1:raise ValueError("expected one input/output")
    constants={t.name:t for t in g.initializer}
    inp=g.input[0].name;out=g.output[0].name
    lengths={inp:frames};attrs={};consumers={}
    for node in g.node:
        if node.domain not in ("","ai.onnx") or len(node.output)!=1:raise ValueError("unsupported node")
        op=node.op_type;y=node.output[0];xs=[x for x in node.input if x not in constants]
        if not xs or any(x not in lengths for x in xs):raise ValueError("unknown input")
        if op in POINTWISE:
            if any(lengths[x]!=lengths[xs[0]] for x in xs):raise ValueError("temporal broadcasting")
            for x in node.input:
                if x in constants and len(constants[x].dims) and constants[x].dims[-1]!=1:raise ValueError("nonlocal constant")
            lengths[y]=lengths[xs[0]]
        elif op in ("Conv","ConvTranspose"):
            at={a.name:h.get_attribute_value(a) for a in node.attribute}
            if set(at)-{"kernel_shape","pads","dilations","strides","group","output_padding"}:raise ValueError("unsupported convolution attributes")
            if len(xs)!=1 or xs[0]!=node.input[0] or len(at.get("pads",[0,0]))!=2:raise ValueError("unsupported convolution")
            k,=at["kernel_shape"];s,=at.get("strides",[1]);d,=at.get("dilations",[1]);p,q=at.get("pads",[0,0]);extra,=at.get("output_padding",[0])
            if min(k,s,d)<1 or min(p,q,extra)<0 or extra:raise ValueError("unsupported geometry")
            e=d*(k-1);n=lengths[xs[0]]
            lengths[y]=(n+p+q-e-1)//s+1 if op=="Conv" else (n-1)*s-p-q+e+1
            attrs[y]=(k,s,d,p,q,at.get("group",1))
        else:raise ValueError("unsupported op "+op)
        if lengths[y]<=0:raise ValueError("empty tensor")
        consumers[y]=xs
    if not 0<=start<stop<=lengths[out]:raise ValueError("invalid crop")
    need={out:(start,stop)}
    def merge(x,a,b):
        a,b=max(a,0),min(b,lengths[x])
        if a>=b:raise ValueError("empty dependency")
        if x in need:a,b=min(a,need[x][0]),max(b,need[x][1])
        need[x]=(a,b)
    def dep(y,a,b):
        if y not in attrs:return a,b
        k,s,d,p,q,_=attrs[y];e=d*(k-1)
        if ops[y]=="Conv":return a*s-p,(b-1)*s-p+e+1
        return ceildiv(a+p-e,s),(b-1+p)//s+1
    ops={n.output[0]:n.op_type for n in g.node}
    for node in reversed(g.node):
        y=node.output[0]
        if y not in need:continue
        a,b=dep(y,*need[y])
        for x in consumers[y]:merge(x,a,b)
    new=[];added=[];uid=0;actual={inp:(0,frames)};names={inp:inp}
    def slice_(x,base,a,b):
        nonlocal uid
        if (a,b)==base:return x
        if not base[0]<=a<b<=base[1]:raise ValueError("slice outside computed tensor")
        uid+=1;prefix=f"__crop_{uid}"
        for suffix,v in (("start",a-base[0]),("end",b-base[0]),("axis",2)):
            added.append(numpy_helper.from_array(np.array([v],dtype=np.int64),prefix+"_"+suffix))
        new.append(h.make_node("Slice",[x,prefix+"_start",prefix+"_end",prefix+"_axis"],[prefix]))
        return prefix
    for node in g.node:
        y=node.output[0]
        if y not in need:continue
        a,b=need[y];op=node.op_type
        if op in POINTWISE:
            ins=[x if x in constants else slice_(names[x],actual[x],a,b) for x in node.input]
            new.append(h.make_node(op,ins,[y],name=node.name));names[y]=y
        else:
            x=node.input[0];da,db=dep(y,a,b);l,r=max(0,da),min(lengths[x],db)
            src=slice_(names[x],actual[x],l,r);k,s,d,p,q,group=attrs[y]
            if op=="Conv":
                # First output's absolute receptive-field origin is da.
                new.append(h.make_node(op,[src,*node.input[1:]],[y],name=node.name,kernel_shape=[k],strides=[s],dilations=[d],group=group,pads=[l-da,db-r]))
                names[y]=y
            else:
                # No pad in local transpose: raw index 0 corresponds to l*s-p.
                raw=y+"__raw_crop";origin=l*s-p;end=origin+(r-l-1)*s+d*(k-1)+1
                new.append(h.make_node(op,[src,*node.input[1:]],[raw],name=node.name,kernel_shape=[k],strides=[s],dilations=[d],group=group,pads=[0,0]))
                names[y]=slice_(raw,(origin,end),a,b)
        actual[y]=(a,b)
    if names[out]!=out:new.append(h.make_node("Identity",[names[out]],[out]))
    # Copy input/output types, fixing only the temporal dimension.
    input_info=onnx.ValueInfoProto();input_info.CopyFrom(g.input[0]);input_info.type.tensor_type.shape.dim[2].dim_value=frames
    output_info=onnx.ValueInfoProto();output_info.CopyFrom(g.output[0]);output_info.type.tensor_type.shape.dim[2].dim_value=stop-start
    used={x for n in new for x in n.input}
    graph=h.make_graph(new,g.name+"-cropped",[input_info],[output_info],[t for t in g.initializer if t.name in used]+added)
    cropped=h.make_model(graph,opset_imports=list(model.opset_import),ir_version=model.ir_version)
    report={"frames":frames,"output":[start,stop],"full_samples":lengths[out],"latent_dependency":need[inp],"layers":[{"name":n.name,"op":n.op_type,"full":lengths[n.output[0]],"needed":list(need[n.output[0]])} for n in g.node if n.output[0] in need]}
    return cropped,report

def main():
    p=argparse.ArgumentParser();p.add_argument("source",type=Path);p.add_argument("output",type=Path);p.add_argument("--frames",type=int,default=36);p.add_argument("--start",type=int,default=6128);p.add_argument("--stop",type=int,default=12304)
    a=p.parse_args();model=onnx.load(a.source)
    cropped,report=specialize(model,a.frames,a.start,a.stop)
    onnx.checker.check_model(cropped)
    onnx.save(cropped,a.output)
    a.output.with_suffix(".json").write_text(json.dumps(report,indent=2)+"\n")
    print(json.dumps({k:v for k,v in report.items() if k!="layers"}))
if __name__=="__main__":main()
