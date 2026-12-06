"""Experimental intentional NSF phase change; not a precision-report generator."""
import copy
import onnx
from onnx import helper as h,TensorProto as T

def stabilize(original):
    m=copy.deepcopy(original)
    if any(a.type in (onnx.AttributeProto.GRAPH,onnx.AttributeProto.GRAPHS) for n in m.graph.node for a in n.attribute):
        raise ValueError('Nested graphs unsupported')
    names={v.name for v in list(m.graph.input)+list(m.graph.output)+list(m.graph.initializer)+list(m.graph.value_info)}
    names|={v for n in m.graph.node for v in list(n.input)+list(n.output)+[n.name]}
    suffix='/dec/m_source/l_sin_gen/CumSum_1'
    found=[n for n in m.graph.node if n.name in (suffix,'fp32_source/'+suffix)]
    if len(found)!=1:raise ValueError('Expected known source phase accumulator')
    n=found[0];prefix=n.name[:-len('CumSum_1')]
    if n.op_type!='CumSum' or len(n.input)!=2 or list(n.output)!=[prefix+'CumSum_1_output_0'] or n.input[0]!=prefix+'Add_8_output_0' or any(a.name not in ('exclusive','reverse') or a.i!=0 for a in n.attribute):
        raise ValueError('Unexpected phase geometry')
    users=[u for u in m.graph.node if n.output[0] in u.input]
    if len(users)!=1 or users[0].name!=prefix+'Mul_15' or users[0].op_type!='Mul':
        raise ValueError('Unexpected phase consumer')
    def fresh(s):
        x='rvc_stable_phase/'+s
        if x in names:raise ValueError('Phase name collision')
        names.add(x);return x
    double_in,double_sum,floor,frac=[fresh(s) for s in ('increments','sum','floor','fraction')]
    nodes=[]
    for u in m.graph.node:
        if u.name!=n.name:nodes.append(copy.deepcopy(u));continue
        nodes.extend([h.make_node('Cast',[n.input[0]],[double_in],name=fresh('cast_in'),to=T.DOUBLE),
            h.make_node('CumSum',[double_in,n.input[1]],[double_sum],name=fresh('cumsum')),
            h.make_node('Floor',[double_sum],[floor],name=fresh('floor_node')),
            h.make_node('Sub',[double_sum,floor],[frac],name=fresh('subtract')),
            h.make_node('Cast',[frac],list(n.output),name=fresh('cast_out'),to=T.FLOAT)])
    del m.graph.node[:];m.graph.node.extend(nodes)
    onnx.checker.check_model(m)
    return m
