#!/usr/bin/env python3
"""Install a separately verified experimental crop into a prepared model root.
Never replace the original split decoder or an existing crop package.
"""
import argparse
import hashlib
import os
from pathlib import Path
import shutil
import tempfile

SOURCE="9a52d0422a3f38bdc9ffd6fecf1bd302bc935cb2fc0add80a6c0f56ab4a42f2a"
CROP="0f54fb8c7fda2d827efac1f7003335a7eaee4629c90bade8589fafdd934ad85d"
MANIFEST=f"dac44-live-crop-v1\nsource_sha256={SOURCE}\ndecoder_sha256={CROP}\nframes=36\nstart=6128\nstop=12304\n"

def digest(path):
    with path.open("rb") as f:return hashlib.file_digest(f,"sha256").hexdigest()

def prepare(root,candidate):
    split=root/"split-v1"
    if digest(split/"latent_decoder.onnx")!=SOURCE or digest(candidate)!=CROP:
        raise ValueError("unqualified source or candidate")
    target=split/"live-crop-v1"
    if target.exists():raise FileExistsError(target)
    tmp=Path(tempfile.mkdtemp(prefix=".live-crop-",dir=split))
    try:
        shutil.copyfile(candidate,tmp/"decoder.onnx")
        if digest(tmp/"decoder.onnx")!=CROP:raise ValueError("copy checksum mismatch")
        (tmp/"manifest.txt").write_text(MANIFEST,encoding="ascii")
        if target.exists():raise FileExistsError(target)
        os.rename(tmp,target)
    finally:
        if tmp.exists():shutil.rmtree(tmp)
    return target

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("root",type=Path);p.add_argument("candidate",type=Path)
    a=p.parse_args();print(prepare(a.root,a.candidate))
