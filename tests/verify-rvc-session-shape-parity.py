#!/usr/bin/env python3
"""Offline CPU comparison of local dynamic graphs with ORT session overrides."""
import argparse
from pathlib import Path
import numpy as np
import onnxruntime as ort
import soundfile as sf

p = argparse.ArgumentParser(description=__doc__)
p.add_argument("--models", type=Path, required=True)
p.add_argument("--speech", type=Path, required=True)
p.add_argument("--rate", type=int, choices=(32000, 40000, 48000), required=True)
a = p.parse_args()
speech, sr = sf.read(a.speech, dtype="float32")
assert sr == 16000 and speech.ndim == 1 and np.isfinite(speech).all()

def session(name, dims):
    o = ort.SessionOptions()
    o.intra_op_num_threads = 2
    o.inter_op_num_threads = 1
    o.graph_optimization_level = ort.GraphOptimizationLevel.ORT_ENABLE_ALL
    for k, v in dims.items():
        o.add_free_dimension_override_by_name(k, v)
    s = ort.InferenceSession(str(a.models / (name + ".onnx")), sess_options=o,
                             providers=["CPUExecutionProvider"])
    s.disable_fallback()
    return s

rng = np.random.default_rng(7)
for name, dims, expected in [
    ("hubert", {"samples": 19200}, (1, 59, 768)),
    ("voice.dec", {"batch": 1, "time": 29}, (1, 29*a.rate//100)),
]:
    old, new = session(name, {}), session(name, dims)
    for i in range(4):
        if name == "hubert":
            audio = np.resize(np.roll(speech, i*1200), 19200).reshape(1, -1)
            if i == 0:
                audio.fill(0)
            feed = {"input_values": audio}
        else:
            pitch = np.full((1, 29), [0, 110, 220, 440][i], dtype=np.float32)
            feed = {"z": rng.normal(0, .1, (1, 192, 29)).astype("f"),
                    "nsff0": pitch, "sid": np.array([0], np.int64)}
        y, z = old.run(None, feed)[0], new.run(None, feed)[0]
        assert y.shape == z.shape == expected
        assert np.isfinite(y).all() and np.isfinite(z).all()
        diff = float(np.max(np.abs(y-z)))
        rel = float(np.linalg.norm(y-z) / max(float(np.linalg.norm(y)), 1e-8))
        # Independent CPU sessions have matched seeded decoder output in the
        # supported graph. Do not silently waive waveform parity on a new graph.
        assert diff <= 1e-4 and rel <= 1e-4, (name, diff, rel)
        print("RVC_SESSION_PARITY", name, a.rate, i, diff, rel, flush=True)
    del old, new
print("RVC_SESSION_PARITY PASS", flush=True)
