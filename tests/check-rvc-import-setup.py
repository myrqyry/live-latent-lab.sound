#!/usr/bin/env python3
"""Read-only local dependency and pinned-template check. No CUDA initialization."""
import argparse
import importlib.util
import json
from pathlib import Path
import os

HERE = Path(__file__).resolve().parent

def load(name):
    spec = importlib.util.spec_from_file_location(name.replace("-", "_"), HERE / (name + ".py"))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module

def check(a):
    import numpy
    import onnx
    import onnxruntime
    import torch
    if not hasattr(torch, "load") or "CPUExecutionProvider" not in onnxruntime.get_available_providers():
        raise RuntimeError("CPU preparation backend unavailable")
    print(f"Python dependencies: torch {torch.__version__}, ONNX {onnx.__version__}, ORT {onnxruntime.__version__}, NumPy {numpy.__version__}", flush=True)
    pack = load("package-rvc-streaming-voice")
    for name, expected in pack.COMMON.items():
        if pack.digest(a.shared / name) != expected:
            raise ValueError(f"Unqualified shared graph: {name}")
    print("Shared ContentVec and RMVPE hashes verified", flush=True)
    importer = load("import-rvc-template")
    rates = set()
    for template in a.template:
        importer.check_pins(template)
        rate = json.loads((template / "voice.json").read_text())["tgt_sr"]
        if rate in rates:
            raise ValueError(f"Duplicate template rate: {rate}")
        rates.add(rate)
        print(f"Verified pinned template: {rate} Hz", flush=True)
    if a.pitch == "fcpe":
        if not a.fcpe_model or pack.digest(a.fcpe_model) != load("prepare-rvc-streaming-package").FCPE_SHA256:
            raise ValueError("Unqualified or missing FCPE graph")
        print("FCPE hash verified", flush=True)
    for label, path in (("Ordinary helper", a.worker), ("Retrieval helper", a.retrieval_worker)):
        if path is None:
            continue
        if not path.is_file() or not os.access(path, os.X_OK):
            raise ValueError(f"{label} is not an executable file")
        print(f"{label}: executable file present (variant not tested)", flush=True)
    print("RVC_SETUP_CHECKED", flush=True)

if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--shared", type=Path, required=True)
    p.add_argument("--template", type=Path, action="append", required=True)
    p.add_argument("--pitch", choices=("rmvpe", "fcpe"), required=True)
    p.add_argument("--fcpe-model", type=Path)
    p.add_argument("--worker", type=Path, required=True)
    p.add_argument("--retrieval-worker", type=Path)
    check(p.parse_args())
