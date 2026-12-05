#!/usr/bin/env python3
"""Check the fixed-profile preparation gate without running neural inference."""
import argparse
import importlib.util
import tempfile
from pathlib import Path

import onnx

p = argparse.ArgumentParser(description=__doc__)
p.add_argument("--voice", type=Path, required=True)
p.add_argument("--static", type=Path, required=True)
a = p.parse_args()
spec = importlib.util.spec_from_file_location(
    "static_encoder", Path(__file__).with_name("prepare-rvc-static-encoder.py"))
m = importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)


def reject(fn, expected):
    try:
        fn()
    except (ValueError, FileExistsError) as e:
        assert expected in str(e), str(e)
        print("REJECT", str(e), flush=True)
    else:
        raise AssertionError(expected)


with tempfile.TemporaryDirectory(prefix="rvc-static-negative.") as tmp:
    root = Path(tmp)
    existing = root / "existing"
    existing.mkdir()
    (existing / "sentinel").write_text("unchanged")
    reject(lambda: m.prepare(a.voice, existing), "existing")
    assert (existing / "sentinel").read_text() == "unchanged"
    reject(lambda: m.prepare(a.static, root / "already-static"), "dynamic tensor contract")
    graph = onnx.load(str(a.voice / "voice.enc.onnx"), load_external_data=False)
    graph.graph.input[0].type.tensor_type.shape.dim[1].dim_param = "other_time"
    reject(lambda: m.specialize(graph), "dynamic tensor contract")
    assert not (root / "already-static").exists()
    assert not list(root.glob(".rvc-static-*"))
print("RVC_STATIC_ENCODER_REJECTIONS PASS", flush=True)
