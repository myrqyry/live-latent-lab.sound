#!/usr/bin/env python3
"""Prepare a local trusted RVC checkpoint for the fixed streaming worker.

Select a pinned template by native rate, import weights, specialize the
encoder, stage a package, and run the selected worker's integrity gate.
No network, automatic fallback, installation or replacement of packages.
"""
import argparse
import hashlib
import importlib.util
import json
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
FCPE_SHA256 = "b7e4f3871b10641869b7ac5a2d56ed94deb37552c0336d77e17ad6e66760adf0"


def digest(path):
    with path.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def module(name, filename):
    spec = importlib.util.spec_from_file_location(name, HERE / filename)
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


def prepare(a):
    output = a.output.absolute()
    if output.exists() or output.is_symlink():
        raise FileExistsError(f"Package already exists: {output}")
    if (a.pitch == "fcpe") != bool(a.fcpe_model):
        raise ValueError("FCPE requires an explicit --fcpe-model; RMVPE does not accept one")
    if a.fcpe_model and (not a.fcpe_model.is_file() or
                         not 0 < a.fcpe_model.stat().st_size <= 64*1024**2 or
                         digest(a.fcpe_model) != FCPE_SHA256):
        raise ValueError("Unqualified FCPE model")
    if not a.checkpoint.is_file() or not 0 < a.checkpoint.stat().st_size <= 512*1024**2:
        raise ValueError("Invalid local checkpoint")
    native_reader=getattr(a,"native_reader",None)
    if native_reader:
        from rvc_native_weights import load_checkpoint
        c=load_checkpoint(a.checkpoint,native_reader)
    else:
        import torch
        c=torch.load(a.checkpoint,map_location="cpu",weights_only=True)
    if c.get("version") != "v2" or c.get("f0") != 1:
        raise ValueError("Expected v2 F0 checkpoint")
    rate = c["config"][-1]
    if not native_reader:del c
    if rate not in (32000, 40000, 48000):
        raise ValueError("Unsupported native voice rate")
    importer = module("rvc_template_import", "import-rvc-template.py")
    matches = []
    for template in a.template:
        path = template.resolve()
        meta = path/"voice.json"
        if not meta.is_file() or not 0 < meta.stat().st_size <= 8192:
            raise ValueError(f"Invalid template metadata: {path}")
        if json.loads(meta.read_text()).get("tgt_sr") == rate:
            importer.check_pins(path)
            matches.append(path)
    if len(matches) != 1:
        raise ValueError(f"Expected one pinned template for {rate} Hz")
    template = matches[0]
    output.parent.mkdir(parents=True, exist_ok=True)
    start = time.perf_counter()
    with tempfile.TemporaryDirectory(prefix=".rvc-prepare-", dir=output.parent) as tmp:
        root = Path(tmp)
        dynamic = root/"dynamic"
        static = root/"static"
        package = root/"package"
        importer.import_voice(template,a.checkpoint,dynamic,native_reader,c if native_reader else None)
        if native_reader:del c
        module("rvc_static_encoder", "prepare-rvc-static-encoder.py").prepare(dynamic, static)
        # Reuse the existing strict voice metadata, shared graph and ONNX gate.
        subprocess.run([sys.executable, str(HERE/"package-rvc-streaming-voice.py"),
                        "--shared", str(a.shared.resolve()), "--voice", str(static),
                        "--output", str(package)], check=True)
        # Own the voice assets: the intermediate export is about to disappear.
        for name in ("voice.enc.onnx", "voice.dec.onnx", "voice.json"):
            link = package/name
            if not link.is_symlink():
                raise RuntimeError("Unexpected packager link contract")
            link.unlink()
            shutil.move(str(static/name), link)
        shutil.copyfile(static/"static-encoder.json", package/"static-encoder.json")
        if a.pitch == "fcpe":
            (package/"rmvpe.onnx").unlink()
            (package/"fcpe.onnx").symlink_to(a.fcpe_model.resolve(strict=True))
        subprocess.run([str(a.worker.resolve(strict=True)), "--verify-package", str(package)],
                       check=True, timeout=40)
        report = {"native_rate":rate, "context":120, "pitch":a.pitch,
                  "checkpoint_sha256":digest(a.checkpoint),
                  "template_sha256":digest(template/"voice.enc.onnx"),
                  "voice_encoder_sha256":digest(package/"voice.enc.onnx"),
                  "voice_decoder_sha256":digest(package/"voice.dec.onnx"),
                  "checkpoint_backend":"native-numpy" if native_reader else "torch-weights-only",
                  "verified":True, "seconds":time.perf_counter()-start}
        (package/"preparation.json").write_text(json.dumps(report,indent=2)+"\n")
        if output.exists() or output.is_symlink():
            raise FileExistsError(f"Package already exists: {output}")
        package.rename(output)
    print("RVC_PREPARED_PACKAGE",output,json.dumps(report),flush=True)


if __name__ == "__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for n in ("shared","checkpoint","worker","output"):
        p.add_argument("--"+n,type=Path,required=True)
    p.add_argument("--template",type=Path,required=True,action="append")
    p.add_argument("--pitch",choices=("rmvpe","fcpe"),default="rmvpe")
    p.add_argument("--fcpe-model",type=Path)
    p.add_argument("--native-reader",type=Path)
    prepare(p.parse_args())
