#!/usr/bin/env python3
"""Synthetic index boundaries and actual worker/package preparation failure gates."""
import argparse
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

import numpy as np

p=argparse.ArgumentParser(description=__doc__)
for n in ("probe","worker","ordinary-worker","voice","package"):
    p.add_argument("--"+n,type=Path,required=True)
a=p.parse_args()

def run(cmd,expected=0):
    r=subprocess.run([str(v) for v in cmd],capture_output=True,text=True,timeout=60)
    assert r.returncode==expected,(cmd,r.returncode,r.stdout,r.stderr)
    return r

def fixture(centers,lists,ids=None):
    """Encode only the explicitly supported little-endian format."""
    def header(count):
        return struct.pack("<IQQQBI",768,count,0,0,1,1)
    n=len(lists);total=sum(len(v) for v in lists)
    b=b"IwFl"+header(total)+struct.pack("<QQ",n,1)
    b+=b"IxF2"+header(n)+struct.pack("<Q",n*768)+np.asarray(centers,dtype="<f4").tobytes()
    b+=bytes(9)+b"ilar"+struct.pack("<QQ",n,3072)+b"full"+struct.pack("<Q",n)
    b+=np.asarray([len(v) for v in lists],dtype="<u8").tobytes()
    cursor=0
    for i,v in enumerate(lists):
        b+=np.asarray(v,dtype="<f4").tobytes()
        row_ids=list(range(cursor,cursor+len(v))) if ids is None else ids[i]
        b+=np.asarray(row_ids,dtype="<u8").tobytes()
        cursor+=len(v)
    return b

def v(x):
    return np.full(768,x,np.float32)

with tempfile.TemporaryDirectory(prefix="rvc-retrieval-gate.") as tmp:
    root=Path(tmp);idx=root/"fixture.index";inp=root/"in.raw";out=root/"out.raw"
    q=np.stack([v(0),v(10),v(1)])
    q.tofile(inp)
    rows=[np.stack([v(0),v(0),v(1),v(2),v(3),v(4),v(5),v(6)]),np.stack([v(10),v(11)])]
    blob=fixture([v(0),v(10)],rows)
    idx.write_bytes(blob)
    r=run([a.probe,idx,inp,out,"1"])
    assert "blended=2" in r.stdout
    # Duplicate exact matches are finite; underpopulated nearest list stays unchanged.
    assert np.array_equal(np.fromfile(out,"<f4").reshape(q.shape),q)
    q2=np.stack([v(.25),v(10)])
    q2.tofile(inp)
    run([a.probe,idx,inp,out,"0.5"])
    y=np.fromfile(out,"<f4").reshape(q2.shape)
    assert np.isfinite(y).all() and not np.array_equal(y[0],q2[0]) and np.array_equal(y[1],q2[1])
    for label,data in [
        ("duplicate ID",fixture([v(0),v(10)],rows,[list(range(7))+[0],[8,9]])),
        ("NaN vector",fixture([v(float("nan")),v(10)],rows)),
        ("trailing bytes",blob+b"x"),("empty",b""),
    ]:
        idx.write_bytes(data)
        run([a.probe,idx],1)
        print("REJECT",label)
    fifo=root/"fifo.index";os.mkfifo(fifo)
    run([a.probe,fifo],1)
    print("REJECT non-regular FIFO")
    run([a.ordinary_worker,"--verify-package",a.package],22)
    run([a.worker,"--verify-package",a.voice],22)
    # Work only in private fixture copies, never mutate original voice assets.
    stage=root/"pkg";stage.mkdir()
    for n in ("hubert.onnx","fcpe.onnx","voice.enc.onnx","voice.dec.onnx","retrieval.index"):
        (stage/n).symlink_to((a.package/n).resolve())
    (stage/"voice.manifest").write_bytes((a.package/"voice.manifest").read_bytes())
    manifest=(a.package/"retrieval.manifest").read_text()
    (stage/"retrieval.manifest").write_text(manifest)
    run([a.worker,"--verify-retrieval-package",stage])
    for label,value in [("wrong voice binding",manifest.replace(manifest.splitlines()[1],"0"*64)),
                        ("wrong index digest",manifest.replace(manifest.splitlines()[3],"0"*64)),
                        ("extra manifest entry",manifest+"x")]:
        (stage/"retrieval.manifest").write_text(value)
        run([a.worker,"--verify-retrieval-package",stage],22)
        print("REJECT",label)
    cli=Path(__file__).with_name("prepare-rvc-retrieval-package.py")
    cmd=[sys.executable,cli,"--voice",a.voice,"--index",a.package/"retrieval.index",
         "--worker",a.worker,"--output",root/"published"]
    run(cmd)
    run([a.worker,"--verify-retrieval-package",root/"published"])
    run(cmd,1)
    wrong=cmd.copy();wrong[wrong.index("--worker")+1]=a.ordinary_worker;wrong[-1]=root/"wrong"
    run(wrong,1)
    assert not (root/"wrong").exists()
    assert not list(root.glob(".rvc-retrieval-*"))
print("RVC_RETRIEVAL_GATE PASS")
