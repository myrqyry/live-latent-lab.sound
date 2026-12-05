#!/usr/bin/env python3
"""Independent NumPy IVF search reference on actual local indexes and features."""
import argparse
import struct
import subprocess
import tempfile
from pathlib import Path
import numpy as np
import onnxruntime as ort
import soundfile as sf

p=argparse.ArgumentParser(description=__doc__)
for n in ("probe","index","hubert","speech"):
    p.add_argument("--"+n,type=Path,required=True)
a=p.parse_args()

# The fixtures are the narrow format supported by our worker. Parse with
# NumPy independently from the C++ reader and use full vectorized sorting.
def read_index(path):
    with path.open("rb") as f:
        h=f.read(53)
        dim,total=struct.unpack_from("<IQ",h,4)
        lists,probe=struct.unpack_from("<QQ",h,37)
        assert h[:4]==b"IwFl" and dim==768 and 0<probe<=lists
        assert f.read(4)==b"IxF2"
        f.seek(33,1)
        assert struct.unpack("<Q",f.read(8))[0]==lists*dim
        centers=np.fromfile(f,"<f4",lists*dim).reshape(lists,dim)
        assert f.read(9)==bytes(9)
        assert f.read(4)==b"ilar"
        assert struct.unpack("<QQ",f.read(16))==(lists,dim*4)
        assert f.read(4)==b"full"
        assert struct.unpack("<Q",f.read(8))[0]==lists
        sizes=np.fromfile(f,"<u8",lists)
        data=[]
        for n in sizes:
            data.append(np.fromfile(f,"<f4",int(n)*dim).reshape(int(n),dim))
            f.seek(int(n)*8,1)
        assert sum(map(len,data))==total and not f.read(1)
    return centers,data,probe

def reference(q,centers,data,probe,blend):
    result=q.copy();n=0
    for i,x in enumerate(q):
        c=np.argsort(np.sum((centers-x)**2,axis=1),kind="stable")[:probe]
        v=np.concatenate([data[j] for j in c],axis=0)
        if len(v)<8:continue
        d=np.sum((v-x)**2,axis=1)
        nearest=np.argsort(d,kind="stable")[:8]
        d=d[nearest].astype("float64")
        weights=(d==0).astype("float64") if d[0]==0 else (d[0]/d)**2
        weights/=weights.sum()
        result[i]=(1-blend)*x+blend*(weights@v[nearest])
        n+=1
    return result,n

centers,data,probe=read_index(a.index)
o=ort.SessionOptions();o.intra_op_num_threads=2;o.inter_op_num_threads=1
s=ort.InferenceSession(str(a.hubert),sess_options=o,providers=["CPUExecutionProvider"])
audio,rate=sf.read(a.speech,dtype="float32")
assert rate==16000 and audio.ndim==1
features=s.run(["features"],{"input_values":np.resize(audio,19200)[None,:]})[0][0]
assert features.shape==(59,768)
# Real speech features plus an exact vector match to cover zero distance.
first=next(v[0] for v in data if len(v)>=8)
queries=np.concatenate([features,first[None,:]])
with tempfile.TemporaryDirectory(prefix="rvc-index-reference.") as tmp:
    root=Path(tmp);inp=root/"in.raw";out=root/"out.raw"
    queries.astype("<f4").tofile(inp)
    for blend in (0.,.5,1.):
        subprocess.run([str(a.probe),str(a.index),str(inp),str(out),str(blend)],check=True)
        actual=np.fromfile(out,"<f4").reshape(queries.shape)
        expected,n=reference(queries,centers,data,probe,blend)
        err=float(np.max(np.abs(actual-expected)))
        assert np.allclose(actual,expected,atol=2e-5,rtol=2e-5),err
        assert np.array_equal(actual,queries) if blend==0 else np.max(np.abs(actual-queries))>1e-4
        print("RVC_RETRIEVAL_REFERENCE",blend,"rows",n,"max_abs",err,flush=True)
    # Header corruption and truncation must be rejected without large allocation.
    with a.index.open("rb") as f:header=f.read(4096)
    for label,b in [("truncated",header),("wrong dimension",header[:4]+struct.pack("<I",256)+header[8:]),
                    ("huge rows",header[:8]+struct.pack("<Q",2**63)+header[16:])]:
        bad=root/"bad.index";bad.write_bytes(b)
        assert subprocess.run([str(a.probe),str(bad)],capture_output=True).returncode==1,label
        print("REJECT",label,flush=True)
print("RVC_RETRIEVAL_REFERENCE PASS",flush=True)
