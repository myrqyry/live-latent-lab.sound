#!/usr/bin/env python3
"""Bind a trusted local IVF-Flat index to an existing FCPE voice package."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import tempfile

def digest(p):
    if not p.is_file() or not 0 < p.stat().st_size <= 512*1024**2:
        raise ValueError(f"Invalid asset: {p}")
    with p.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()

def prepare(voice, index, worker, output):
    if output.exists() or output.is_symlink():
        raise FileExistsError(output)
    voice = voice.resolve(strict=True)
    index = index.resolve(strict=True)
    sha = digest(index)
    with index.open("rb") as f:
        if f.read(8) != b"IwFl\x00\x03\x00\x00":
            raise ValueError("Expected trusted 768-dimensional IVF-Flat index")
    enc, dec = (digest(p) for p in (voice/"voice.enc.onnx", voice/"voice.dec.onnx"))
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix=".rvc-retrieval-", dir=output.parent) as tmp:
        stage = Path(tmp)/"package"
        stage.mkdir()
        for name in ("hubert.onnx", "fcpe.onnx", "voice.enc.onnx", "voice.dec.onnx"):
            (stage/name).symlink_to((voice/name).resolve(strict=True))
        for name in ("voice.json", "voice.manifest"):
            source = voice/name
            if not source.is_file() or source.stat().st_size>8192:
                raise ValueError("Invalid voice metadata")
            shutil.copyfile(source, stage/name)
        (stage/"retrieval.index").symlink_to(index)
        (stage/"retrieval.manifest").write_text(f"RVS1-RETRIEVAL-V1\n{enc}\n{dec}\n{sha}\n")
        subprocess.run([str(worker.resolve(strict=True)), "--verify-retrieval-package", str(stage)],check=True,timeout=60)
        (stage/"retrieval.json").write_text(json.dumps({"voice_encoder_sha256":enc,"voice_decoder_sha256":dec,"index_sha256":sha,"blend":0.5,"verified":True},indent=2)+"\n")
        if output.exists() or output.is_symlink():
            raise FileExistsError(output)
        stage.rename(output)
    print("RVC_RETRIEVAL_PACKAGE",output,flush=True)

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for n in ("voice","index","worker","output"):
        p.add_argument("--"+n,type=Path,required=True)
    a=p.parse_args()
    prepare(a.voice,a.index,a.worker,a.output.absolute())
