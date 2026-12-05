#!/usr/bin/env python3
"""End-to-end preparation of a real local checkpoint into a verified package."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile

p=argparse.ArgumentParser(description=__doc__)
for n in ("shared","checkpoint","reference","worker","output"):
    p.add_argument("--"+n,type=Path,required=True)
p.add_argument("--template",type=Path,required=True,action="append")
p.add_argument("--fcpe-model",type=Path)
a=p.parse_args()
cli=Path(__file__).with_name("prepare-rvc-streaming-package.py")
cmd=[sys.executable,str(cli),"--shared",str(a.shared),
     "--checkpoint",str(a.checkpoint),"--worker",str(a.worker),"--output",str(a.output)]
for template in a.template:cmd+=["--template",str(template)]
if a.fcpe_model:
    cmd+=["--pitch","fcpe","--fcpe-model",str(a.fcpe_model)]
subprocess.run(cmd,check=True)
def digest(path):
    with path.open("rb") as f:return hashlib.file_digest(f,"sha256").hexdigest()
for n in ("voice.enc.onnx","voice.dec.onnx","voice.json"):
    assert not (a.output/n).is_symlink()
    assert digest(a.output/n)==digest(a.reference/n),n
assert (a.output/"hubert.onnx").resolve()==(a.shared/"hubert.onnx").resolve()
assert (a.output/("fcpe.onnx" if a.fcpe_model else "rmvpe.onnx")).is_file()
assert not (a.output/("rmvpe.onnx" if a.fcpe_model else "fcpe.onnx")).exists()
report=json.loads((a.output/"preparation.json").read_text())
assert report["checkpoint_sha256"]==digest(a.checkpoint) and report["verified"] is True
subprocess.run([str(a.worker),"--verify-package",str(a.output)],check=True)
before={n:digest(a.output/n) for n in ("voice.enc.onnx","voice.dec.onnx","voice.manifest")}
r=subprocess.run(cmd,capture_output=True,text=True)
assert r.returncode!=0 and "already exists" in r.stderr,r.stderr
assert before=={n:digest(a.output/n) for n in before}
# Wrong variant must fail verification and never publish a package.
if a.fcpe_model:
    with tempfile.TemporaryDirectory(prefix="rvc-prep-negative.",dir=a.output.parent) as tmp:
        bad=Path(tmp)/"bad.onnx";bad.write_bytes(b"not the pinned FCPE model")
        dest=Path(tmp)/"invalid"
        args=cmd.copy();args[args.index("--output")+1]=str(dest)
        args[args.index("--fcpe-model")+1]=str(bad)
        r=subprocess.run(args,capture_output=True,text=True)
        assert r.returncode!=0 and not dest.exists() and not list(Path(tmp).glob(".rvc-prepare-*")),r.stderr
print("RVC_PREPARED_PACKAGE PASS",a.output,flush=True)
