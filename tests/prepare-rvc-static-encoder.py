#!/usr/bin/env python3
"""Prepare a trusted split RVC export for the fixed RVS1 120-frame worker.

Not a general dynamic RVC export: batch=1, lengths=[120], context=120.
The public lengths input is retained for the existing worker ABI, but its
value is specialized. Never use this export for other sequence lengths.
"""
import argparse
import hashlib
import json
import shutil
import tempfile
from pathlib import Path

import numpy as np
import onnx
import onnxruntime as ort

CONTEXT = 120
INPUTS = {
    "phone": (onnx.TensorProto.FLOAT, ("batch", "time", 768)),
    "lengths": (onnx.TensorProto.INT64, ("batch",)),
    "pitch": (onnx.TensorProto.INT64, ("batch", "time")),
    "sid": (onnx.TensorProto.INT64, ("batch",)),
    "noise": (onnx.TensorProto.FLOAT, ("batch", 192, "time")),
}
OUTPUTS = {
    "z": (onnx.TensorProto.FLOAT, ("batch", 192, "time")),
    "x_mask": (onnx.TensorProto.FLOAT, ("batch", 1, "time")),
}


def digest(path):
    if not path.is_file() or not 0 < path.stat().st_size <= 512 * 1024**2:
        raise ValueError(f"Invalid local graph: {path}")
    with path.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def contract(values, expected):
    if [v.name for v in values] != list(expected):
        raise ValueError("Unexpected dynamic RVC tensor names")
    for value in values:
        dtype, shape = expected[value.name]
        t = value.type.tensor_type
        actual = tuple(d.dim_param if d.HasField("dim_param") else d.dim_value
                       for d in t.shape.dim)
        if t.elem_type != dtype or actual != shape:
            raise ValueError(f"Unexpected dynamic tensor contract: {value.name}")


def subgraphs(graph):
    yield graph
    for node in graph.node:
        for a in node.attribute:
            if a.type == onnx.AttributeProto.GRAPH:
                yield from subgraphs(a.g)
            elif a.type == onnx.AttributeProto.GRAPHS:
                for g in a.graphs:
                    yield from subgraphs(g)


def specialize(model):
    from onnx.external_data_helper import _get_all_tensors
    if any(t.external_data or t.data_location == onnx.TensorProto.EXTERNAL
           for t in _get_all_tensors(model)):
        raise ValueError("External tensor data is not supported")
    onnx.checker.check_model(model)
    contract(model.graph.input, INPUTS)
    contract(model.graph.output, OUTPUTS)
    name = "rvc_fixed_length"
    graphs = list(subgraphs(model.graph))
    for g in graphs:
        names = {v.name for v in (*g.input, *g.output, *g.value_info, *g.initializer)}
        names.update(v for n in g.node for v in (*n.input, *n.output))
        if name in names:
            raise ValueError("Fixed-length name collision")
        if g is not model.graph and "lengths" in names:
            raise ValueError("Unexpected nested lengths dependency")
    for v in (*model.graph.input, *model.graph.output):
        for d in v.type.tensor_type.shape.dim:
            if d.dim_param == "batch":
                d.dim_value = 1
            elif d.dim_param == "time":
                d.dim_value = CONTEXT
    count = 0
    for n in model.graph.node:
        for i, v in enumerate(n.input):
            if v == "lengths":
                n.input[i] = name
                count += 1
    if not count:
        raise ValueError("Missing dynamic length dependency")
    model.graph.initializer.append(
        onnx.numpy_helper.from_array(np.array([CONTEXT], np.int64), name))
    onnx.checker.check_model(model)
    return count


def session(path, optimized=None):
    opt = ort.SessionOptions()
    opt.intra_op_num_threads = 2
    opt.inter_op_num_threads = 1
    opt.graph_optimization_level = ort.GraphOptimizationLevel.ORT_ENABLE_BASIC
    if optimized:
        opt.optimized_model_filepath = str(optimized)
    s = ort.InferenceSession(str(path), sess_options=opt, providers=["CPUExecutionProvider"])
    s.disable_fallback()
    if s.get_providers() != ["CPUExecutionProvider"]:
        raise RuntimeError("Expected explicit offline CPU provider")
    return s


def compare(original, optimized):
    a, b = session(original), session(optimized)
    rng = np.random.default_rng(7)
    report = []
    for i in range(6):
        phone = rng.normal(size=(1, CONTEXT, 768)).astype(np.float32)
        if i == 0:
            phone.fill(0)
        pitch = rng.integers(1, 256, (1, CONTEXT), dtype=np.int64)
        if i < 2:
            pitch.fill(1 if i == 0 else 255)
        feed = {
            "phone": phone, "lengths": np.array([CONTEXT], np.int64),
            "pitch": pitch, "sid": np.array([0], np.int64),
            "noise": rng.normal(size=(1, 192, CONTEXT)).astype(np.float32),
        }
        z, mask = a.run(["z", "x_mask"], feed)
        new, newmask = b.run(["z", "x_mask"], feed)
        if (z.shape != (1, 192, CONTEXT) or new.shape != z.shape or
                mask.shape != (1, 1, CONTEXT) or not np.array_equal(mask, newmask) or
                not np.isfinite(z).all() or not np.isfinite(new).all()):
            raise ValueError("Specialized encoder output contract")
        delta = new - z
        absolute = float(np.max(np.abs(delta)))
        relative = float(np.linalg.norm(delta) / max(np.linalg.norm(z), 1e-8))
        if absolute > 1e-4 or relative > 1e-5:
            raise ValueError(f"Specialized encoder parity: {absolute}, {relative}")
        report.append({"case": i, "max_abs": absolute, "relative_l2": relative})
    # A different context must fail shape validation, not silently truncate.
    feed["phone"] = feed["phone"][:, :-1, :]
    try:
        b.run(["z"], feed)
    except ort.capi.onnxruntime_pybind11_state.InvalidArgument:
        pass
    else:
        raise ValueError("Specialized encoder accepted wrong context shape")
    return report


def prepare(voice, output):
    if output.exists() or output.is_symlink():
        raise FileExistsError(output)
    src = voice / "voice.enc.onnx"
    dec = voice / "voice.dec.onnx"
    meta = voice / "voice.json"
    if not meta.is_file() or meta.stat().st_size > 8192:
        raise ValueError("Invalid voice metadata")
    m = json.loads(meta.read_text())
    if (m["version"] != "v2" or m["if_f0"] != 1 or m["inter_channels"] != 192
            or m["tgt_sr"] not in (32000, 40000, 48000)):
        raise ValueError("Unsupported streaming voice profile")
    source_hashes = {p.name: digest(p) for p in (src, dec)}
    graph = onnx.load(str(src), load_external_data=False)
    before = len(graph.graph.node)
    specialize(graph)
    output.parent.mkdir(parents=True, exist_ok=True)
    stage = Path(tempfile.mkdtemp(prefix=".rvc-static-", dir=output.parent))
    try:
        pre = stage / "static-pre.onnx"
        target = stage / "voice.enc.onnx"
        onnx.save(graph, str(pre))
        session(pre, target)
        pre.unlink()
        result = onnx.load(str(target), load_external_data=False)
        onnx.checker.check_model(result)
        after = len(result.graph.node)
        if after >= before or any(n.op_type == "If" for n in result.graph.node):
            raise ValueError("Expected static encoder simplification")
        checks = compare(src, target)
        shutil.copyfile(dec, stage / dec.name)
        shutil.copyfile(meta, stage / meta.name)
        if digest(stage / dec.name) != source_hashes[dec.name]:
            raise ValueError("Decoder copy changed")
        report = {"context": CONTEXT, "lengths": [CONTEXT], "batch": 1,
                  "ort_version": ort.__version__, "source_sha256": source_hashes,
                  "encoder_sha256": digest(target), "nodes_before": before,
                  "nodes_after": after, "checks": checks, "pass": True}
        (stage / "static-encoder.json").write_text(json.dumps(report, indent=2) + "\n")
        if output.exists() or output.is_symlink():
            raise FileExistsError(output)
        stage.rename(output)
    except BaseException:
        shutil.rmtree(stage)
        raise
    print("RVC_STATIC_ENCODER", json.dumps(report), flush=True)


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--voice", type=Path, required=True)
    p.add_argument("--output", type=Path, required=True)
    a = p.parse_args()
    prepare(a.voice.resolve(), a.output.absolute())
