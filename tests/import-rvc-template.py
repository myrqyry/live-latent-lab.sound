#!/usr/bin/env python3
"""Local experimental FP32 split-ONNX weight substitution, no graph tracing.
Only the exact independently qualified template and checkpoint profile are accepted.
"""
import argparse
import hashlib
import json
import re
import shutil
import tempfile
import time
from pathlib import Path

PINS = {40000: {
    "voice.enc.onnx": "318dec654574b16138de98609d256c1a827d4ad8842ef6a3fdd1893d4cd1c456",
    "voice.dec.onnx": "e61c19447a1cb1763c6381f7d5250aaba60117a4162a800996659a7899344a5f",
    "voice.json": "be86c1abe5ff25eb938737c067e4d9e142ed0d70b950ea927aa4eda7bca1d734",
}, 32000: {
    "voice.enc.onnx": "2df11a8c346f49899e34b57ed5489306ae7998502dae5ace6caa534cb0d09205",
    "voice.dec.onnx": "dcc19ac65b0898d0cc793af4b0386ff6550fee1f1a2bcb75f9a060126ff64433",
    "voice.json": "3b59f689e24997d6dbd1df10c0520425668c5aa5a818673a9bfd90a1978a013c",
}, 48000: {
    "voice.enc.onnx": "17414b1fb46b3fbb66046a82f5b1be5e576de5cefd7df23679235b884a691d0e",
    "voice.dec.onnx": "28947f2f27767e4b8616ac001ce9a464304ae3669a86154cef6a45aae78f0f43",
    "voice.json": "d3aa2733a5f57c1c2a0e7e621e2010e496931c13b13e2c24f6424adf1c8f8d1a",
}}
TRANSPOSE = {"onnx::MatMul_4658": "enc_p.emb_phone.weight",
             "onnx::MatMul_979": "dec.m_source.l_linear.weight"}

def check_pins(root):
    metadata=root/"voice.json"
    if not metadata.is_file() or not 0 < metadata.stat().st_size <= 8192:
        raise ValueError("Invalid template metadata")
    with metadata.open("rb") as f:
        digest=hashlib.file_digest(f,"sha256").hexdigest()
    rates=[rate for rate,pins in PINS.items() if pins["voice.json"]==digest]
    if len(rates)!=1:
        raise ValueError("Unqualified template metadata")
    for name, expected in PINS[rates[0]].items():
        p = root / name
        if not p.is_file() or not 0 < p.stat().st_size <= 512*1024**2:
            raise ValueError(f"Invalid template: {name}")
        with p.open("rb") as f:
            if hashlib.file_digest(f, "sha256").hexdigest() != expected:
                raise ValueError(f"Unqualified template: {name}")

def import_voice(template, checkpoint, output, native_reader=None, loaded=None):
    import onnx
    import numpy as np
    from onnx import numpy_helper
    check_pins(template)
    meta = json.loads((template/"voice.json").read_text())
    if output.exists() or output.is_symlink():
        raise FileExistsError(output)
    if not checkpoint.is_file() or not 0 < checkpoint.stat().st_size <= 512*1024**2:
        raise ValueError("Invalid checkpoint size")
    if native_reader:
        from rvc_native_weights import load_checkpoint,weight_norm
        c=loaded if loaded is not None else load_checkpoint(checkpoint,native_reader)
    else:
        import torch
        torch.set_num_threads(2)
        c=loaded if loaded is not None else torch.load(checkpoint,map_location="cpu",weights_only=True)
    if c.get("version") != "v2" or c.get("f0") != 1:
        raise ValueError("Expected v2 F0 checkpoint")
    sd = c["weight"]
    cfg = list(c["config"])
    cfg[-3] = sd["emb_g.weight"].shape[0]
    if cfg != meta["config"]:
        raise ValueError("Checkpoint configuration does not match the qualified native-rate template")
    used = set()
    def parameter(key):
        if key not in sd:
            raise ValueError(f"Missing checkpoint tensor {key}")
        x = sd[key]
        if native_reader:
            if not isinstance(x,np.ndarray) or x.dtype!=np.float32 or not np.isfinite(x).all():raise ValueError(f"Invalid native tensor {key}")
            used.add(key);return x
        if not isinstance(x, torch.Tensor) or x.dtype not in (torch.float16, torch.float32):
            raise ValueError(f"Unsupported checkpoint tensor {key}")
        x = x.detach().float()
        if not torch.isfinite(x).all():
            raise ValueError(f"Nonfinite checkpoint tensor {key}")
        used.add(key)
        return x
    output.parent.mkdir(parents=True, exist_ok=True)
    stage = Path(tempfile.mkdtemp(prefix=".rvc-import-", dir=output.parent))
    try:
        for name in ("voice.enc.onnx", "voice.dec.onnx"):
            model = onnx.load(str(template/name), load_external_data=False)
            for i,tensor in enumerate(model.graph.initializer):
                name_in_graph=tensor.name
                key=TRANSPOSE.get(name_in_graph,name_in_graph.removeprefix("net_g."))
                if re.fullmatch(r"enc_p\.encoder\.attn_layers\.\d+\.emb_rel_[kv]\.1",key):
                    key=key[:-2]
                if key in sd:
                    v=parameter(key)
                elif key.endswith(".weight") and key+"_g" in sd and key+"_v" in sd:
                    v=weight_norm(parameter(key+"_v"),parameter(key+"_g")) if native_reader else torch._weight_norm(parameter(key+"_v"),parameter(key+"_g"),0)
                else:
                    raise ValueError(f"Unmapped initializer {name_in_graph}")
                if name_in_graph in TRANSPOSE:
                    v=v.T
                if list(v.shape)!=list(tensor.dims) or not (np.isfinite(v).all() if native_reader else torch.isfinite(v).all()):
                    raise ValueError(f"Invalid weight shape/value: {name_in_graph}")
                if tensor.data_type!=onnx.TensorProto.FLOAT:
                    raise ValueError(f"Unsupported template type: {name_in_graph}")
                model.graph.initializer[i].CopyFrom(numpy_helper.from_array(np.ascontiguousarray(v if native_reader else v.numpy()),name_in_graph))
            onnx.checker.check_model(model)
            onnx.save_model(model,str(stage/name))
        if used != set(sd):
            raise ValueError(f"Unexpected checkpoint keys: {sorted(set(sd)-used)[:8]}")
        (stage/"voice.json").write_text(json.dumps(meta,indent=2))
        if output.exists() or output.is_symlink():
            raise FileExistsError(output)
        stage.rename(output)
    except BaseException:
        shutil.rmtree(stage)
        raise

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for name in ("template","checkpoint","output"):
        p.add_argument("--"+name,type=Path,required=True)
    p.add_argument("--native-reader",type=Path,help="Explicit experimental local checkpoint extractor (no torch)")
    a=p.parse_args()
    start=time.perf_counter()
    import_voice(a.template,a.checkpoint,a.output,a.native_reader)
    print(f"RVC_TEMPLATE_IMPORTED {a.output} seconds={time.perf_counter()-start:.3f}",flush=True)
