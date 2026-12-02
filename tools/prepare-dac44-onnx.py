#!/usr/bin/env python3
"""Split a pinned DAC decoder at its actual RVQ sum. No model execution."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import tempfile

import onnx

REVISION = "c831ed0363c5e97ab0026399fe0ecb01f7a392bd"
SOURCES = {
    "encoder_model.onnx": (90550088, "d81082939351ed88323c4943fe51b221a72087e0da4eb03263e3f5d12a3d890d"),
    "decoder_model.onnx": (217114975, "df9d3700d34b96223fe6b985ce3a0219409c4677e54300a697a1246a9504af44"),
}
CUMULATIVE = ["/Add_output_0"] + [f"/Add_{i}_output_0" for i in range(1, 9)]


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def prepare(root):
    for name, (size, sha) in SOURCES.items():
        path = root / name
        if path.stat().st_size != size or digest(path) != sha:
            raise ValueError(f"Unqualified model: {name}; expected pinned FP32 revision")
    final = root / "split-v1"
    if final.exists():
        raise FileExistsError(f"Existing split directory: {final}; use it or a fresh model directory")
    model = onnx.load(root / "decoder_model.onnx", load_external_data=False)
    if any(t.data_location == onnx.TensorProto.EXTERNAL for t in model.graph.initializer):
        raise ValueError("External tensor data not supported")
    first = [n for n in model.graph.node if n.name == "/decoder/conv1/Conv"]
    if len(first) != 1 or first[0].input[0] != CUMULATIVE[-1]:
        raise ValueError("Unexpected decoder boundary")
    info = {v.name: v for v in model.graph.value_info}
    for name in CUMULATIVE:
        ty = info[name].type.tensor_type
        if ty.elem_type != onnx.TensorProto.FLOAT or len(ty.shape.dim) != 3 or ty.shape.dim[1].dim_value != 1024:
            raise ValueError("Unexpected latent tensor geometry")
    tmp = Path(tempfile.mkdtemp(prefix=".dac44-split-", dir=root))
    try:
        extractor = onnx.utils.Extractor(model)
        parts = {
            "rvq.onnx": extractor.extract_model(["audio_codes"], CUMULATIVE),
            "latent_decoder.onnx": extractor.extract_model([CUMULATIVE[-1]], ["audio_values"]),
        }
        for name, part in parts.items():
            onnx.checker.check_model(part)
            onnx.save(part, tmp / name)
        manifest = {"schema": 1, "upstream": "onnx-community/dac_44khz-ONNX", "revision": REVISION,
                    "source_sha256": {name: sha for name, (_, sha) in SOURCES.items()},
                    "derived_sha256": {name: digest(tmp / name) for name in parts},
                    "sample_rate": 44100, "hop": 512, "codebooks": 9, "latent_dim": 1024,
                    "latent_boundary": CUMULATIVE[-1]}
        (tmp / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
        os.rename(tmp, final)
    finally:
        if tmp.exists():
            shutil.rmtree(tmp)
    return final


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("models", type=Path)
    args = parser.parse_args()
    print(prepare(args.models))
