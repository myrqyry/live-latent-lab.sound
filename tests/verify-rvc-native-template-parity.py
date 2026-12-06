"""Compare trusted local native-substituted graphs against pinned FP32 exports."""
import argparse,copy,json,statistics
from pathlib import Path
import numpy as np
import onnx
import onnxruntime as ort
from onnx import numpy_helper
p=argparse.ArgumentParser()
p.add_argument('--reference',type=Path,required=True)
p.add_argument('--candidate',type=Path,required=True)
a=p.parse_args()
rng=np.random.default_rng(42)
def session(m):
    so=ort.SessionOptions();so.intra_op_num_threads=2;so.inter_op_num_threads=1
    return ort.InferenceSession(m.SerializeToString(),so,providers=['CPUExecutionProvider'])
for name in ('voice.enc.onnx','voice.dec.onnx'):
    ref,cand=[onnx.load(str(root/name)) for root in (a.reference,a.candidate)]
    x,y=[{i.name:numpy_helper.to_array(i) for i in m.graph.initializer} for m in (ref,cand)]
    assert x.keys()==y.keys()
    diff=0;maxerr=0
    for k in x:
        assert x[k].shape==y[k].shape and x[k].dtype==y[k].dtype
        assert np.isfinite(y[k]).all()
        err=float(np.max(np.abs(x[k]-y[k])))
        maxerr=max(maxerr,err);diff+=not np.array_equal(x[k],y[k])
        assert np.allclose(x[k],y[k],rtol=2e-6,atol=1e-7),k
    graphs=[copy.deepcopy(m) for m in (ref,cand)]
    for m in graphs:del m.graph.initializer[:]
    assert graphs[0].SerializeToString()==graphs[1].SerializeToString()
    for m in (ref,cand):
        for n in m.graph.node:
            if n.op_type.startswith('Random'):
                attrs=[x for x in n.attribute if x.name!='seed'];del n.attribute[:];n.attribute.extend(attrs+[onnx.helper.make_attribute('seed',42.)])
    r,c=session(ref),session(cand)
    cases=[]
    for f in (0,110,440):
        if name.endswith('enc.onnx'):
            feed=dict(phone=rng.normal(0,.4,(1,120,768)).astype('f'),lengths=np.array([120],np.int64),pitch=np.full((1,120),max(1,f//3),np.int64),sid=np.zeros(1,np.int64),noise=rng.normal(0,1,(1,192,120)).astype('f'))
        else:
            feed=dict(z=rng.normal(0,.6,(1,192,29)).astype('f'),nsff0=np.full((1,29),f,'f'),sid=np.zeros(1,np.int64))
        outs=r.run(None,feed);alt=c.run(None,feed)
        for i,(u,v) in enumerate(zip(outs,alt)):
            assert u.shape==v.shape and np.isfinite(v).all()
            peak=float(np.max(np.abs(u-v)));rel=float(np.linalg.norm(u-v)/max(np.linalg.norm(u),1e-12))
            if i:assert np.array_equal(u,v)
            else:assert peak<=.002 and rel<=.002,(name,peak,rel)
            cases.append(dict(peak=peak,relative=rel))
    print(json.dumps(dict(graph=name,initializers=len(x),changed_initializers=diff,max_weight_error=maxerr,outputs=cases)),flush=True)
    del ref,cand,graphs,r,c,x,y
assert (a.reference/'voice.json').read_text()==(a.candidate/'voice.json').read_text()
print('RVC_NATIVE_TEMPLATE_PARITY PASS')
