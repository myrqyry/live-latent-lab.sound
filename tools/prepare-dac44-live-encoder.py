#!/usr/bin/env python3
"""Prepare the separately qualified live encoder graphs without replacing the original."""
import argparse
from pathlib import Path
import hashlib, tempfile, shutil, os
SOURCE="d81082939351ed88323c4943fe51b221a72087e0da4eb03263e3f5d12a3d890d"
MODELS={"encoder-seed.onnx":"cdb0bd57f05342a84899ec90eec3910aee3ee8007531ab9bc3975ee30cb37760",
        "encoder-partial.onnx":"d87ffcae6c865f16029790e3f3eb26557f6fc37593f005f65bda3645f986d7ad"}
MANIFEST=f"dac44-live-encoder-v1\nsource_sha256={SOURCE}\nseed_sha256={MODELS['encoder-seed.onnx']}\npartial_sha256={MODELS['encoder-partial.onnx']}\nframes=36\nstride=64\n"
def digest(p):
    with p.open("rb") as f:return hashlib.file_digest(f,"sha256").hexdigest()
def prepare(root,candidates):
    if digest(root/"encoder_model.onnx")!=SOURCE:raise ValueError("unqualified source")
    target=root/"split-v1/live-encoder-v1"
    if target.exists():raise FileExistsError(target)
    tmp=Path(tempfile.mkdtemp(prefix=".live-encoder-",dir=target.parent))
    try:
        for name,expected in MODELS.items():
            shutil.copyfile(candidates/name,tmp/name)
            if digest(tmp/name)!=expected:raise ValueError("unqualified candidate")
        (tmp/"manifest.txt").write_text(MANIFEST,encoding="ascii")
        if target.exists():raise FileExistsError(target)
        os.rename(tmp,target)
    finally:
        if tmp.exists():shutil.rmtree(tmp)
    return target
if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("root",type=Path);p.add_argument("candidates",type=Path);a=p.parse_args();print(prepare(a.root,a.candidates))
