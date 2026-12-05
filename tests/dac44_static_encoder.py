"""Research-only fixed live shape; preserve all nodes and weights."""
import argparse
from pathlib import Path
import onnx
from onnx import TensorProto as T
def specialize(model):
    g=model.graph
    expected=[("input_values",T.FLOAT,("batch_size","num_channels","sequence_length")),
              ("audio_codes",T.INT64,("batch_size",9,"floor(floor(floor(floor(sequence_length/2)/4)/8)/8)"))]
    if len(g.input)!=1 or len(g.output)!=1:raise ValueError("unexpected encoder contract")
    for v,(name,dtype,dims) in zip([g.input[0],g.output[0]],expected):
        typ=v.type.tensor_type
        actual=tuple(d.dim_param if d.HasField("dim_param") else d.dim_value for d in typ.shape.dim)
        if (v.name,typ.elem_type,actual)!=(name,dtype,dims):raise ValueError("unexpected encoder contract")
    result=onnx.ModelProto();result.CopyFrom(model)
    for v,shape in zip([result.graph.input[0],result.graph.output[0]],[(1,1,18432),(1,9,36)]):
        for dim,n in zip(v.type.tensor_type.shape.dim,shape):dim.dim_value=n
    return result
if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("source",type=Path);p.add_argument("output",type=Path);a=p.parse_args()
    model=onnx.load(a.source);onnx.checker.check_model(model)
    result=specialize(model);onnx.checker.check_model(result)
    onnx.save(result,a.output)
    print("STATIC_ENCODER_SAVED",a.output)
