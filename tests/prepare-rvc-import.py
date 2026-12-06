#!/usr/bin/env python3
"""Offline OBS import entry point; publish only a verified complete package."""
import argparse
import ctypes
import importlib.util
import os
from pathlib import Path
import shutil
import signal
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent

def load(name):
    spec = importlib.util.spec_from_file_location(name.replace("-", "_"), HERE / (name + ".py"))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module

def publish(source, target):
    # Linux native import. Atomically refuse even an empty competing directory.
    libc = ctypes.CDLL(None, use_errno=True)
    rename = libc.renameat2
    rename.argtypes = [ctypes.c_int, ctypes.c_char_p, ctypes.c_int, ctypes.c_char_p, ctypes.c_uint]
    rename.restype = ctypes.c_int
    if rename(-100, os.fsencode(source), -100, os.fsencode(target), 1):
        code = ctypes.get_errno()
        raise OSError(code, os.strerror(code), str(target))

def prepare(a):
    target = a.output.absolute()
    if target.exists() or target.is_symlink():
        raise FileExistsError(target)
    if bool(a.index) != bool(a.retrieval_worker) or (a.index and a.pitch != "fcpe"):
        raise ValueError("An index requires FCPE and an explicit retrieval helper")
    if a.index:
        if not a.index.is_file() or not 0 < a.index.stat().st_size <= 512*1024**2:
            raise ValueError("Invalid local index")
        with a.index.open("rb") as f:
            if f.read(8) != b"IwFl\x00\x03\x00\x00":
                raise ValueError("Expected 768-dimensional IVF-Flat index")
    target.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix=".rvc-obs-import-", dir=target.parent) as tmp:
        root = Path(tmp)
        base = root / "voice"
        print("Importing checkpoint and specializing encoder", flush=True)
        args = argparse.Namespace(**vars(a))
        args.output = base
        load("prepare-rvc-streaming-package").prepare(args)
        if a.precision_report:
            print("Checking prequalified mixed-precision decoder", flush=True)
            load("rvc_precision_import").apply_decoder(base,a.precision_report)
            subprocess.run([str(a.worker.resolve(strict=True)), "--verify-package", str(base)], check=True, timeout=60)
        result = base
        if a.index:
            print("Pairing voice index", flush=True)
            result = root / "indexed"
            load("prepare-rvc-retrieval-package").prepare(base, a.index, a.retrieval_worker, result)
            # The base is scratch: final voice graphs must own their bytes.
            for name in ("voice.enc.onnx", "voice.dec.onnx"):
                link = result / name
                if not link.is_symlink() or link.resolve() != (base / name).resolve():
                    raise RuntimeError("Unexpected retrieval staging layout")
                link.unlink()
                shutil.move(str(base / name), link)
            for name in ("preparation.json", "static-encoder.json") + (("decoder-precision.json",) if a.precision_report else ()):
                shutil.copyfile(base / name, result / name)
            subprocess.run([str(a.retrieval_worker.resolve(strict=True)),
                            "--verify-retrieval-package", str(result)], check=True, timeout=60)
        publish(result, target)
    print("RVC_OBS_IMPORT_READY", target, flush=True)

if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    for n in ("shared","checkpoint","worker","output"):
        p.add_argument("--"+n, type=Path, required=True)
    p.add_argument("--template", type=Path, action="append", required=True)
    p.add_argument("--pitch", choices=("rmvpe","fcpe"), default="rmvpe")
    p.add_argument("--fcpe-model", type=Path)
    p.add_argument("--native-reader",type=Path,help="Experimental standalone native checkpoint extractor")
    p.add_argument("--precision-report", type=Path, help="Explicit trusted local CUDA qualification report")
    p.add_argument("--index", type=Path)
    p.add_argument("--retrieval-worker", type=Path)
    def cancelled(*_):
        raise SystemExit(130)
    signal.signal(signal.SIGTERM, cancelled)
    prepare(p.parse_args())
