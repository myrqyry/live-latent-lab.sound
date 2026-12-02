#!/usr/bin/env python3
"""Run real native CUDA parity and require actual provider placement evidence."""
import argparse
import collections
import json
import pathlib
import subprocess
import tempfile

p=argparse.ArgumentParser(description=__doc__)
p.add_argument("probe",type=pathlib.Path)
p.add_argument("models",type=pathlib.Path)
a=p.parse_args()
with tempfile.TemporaryDirectory(prefix="dac44-cuda-profile-") as work:
    r=subprocess.run([str(a.probe),str(a.models),str(pathlib.Path(work)/"profile")],
                     capture_output=True,text=True,timeout=120)
    print(r.stdout,end="")
    if r.returncode:
        raise RuntimeError(r.stderr)
    profiles={}
    for line in r.stdout.splitlines():
        if line.startswith("DAC44_PROFILE "):
            f=pathlib.Path(line.removeprefix("DAC44_PROFILE "))
            assert f.parent==pathlib.Path(work)
            label=f.name.split("_",1)[0].removeprefix("profile-")
            events=[e for e in json.loads(f.read_text()) if e.get("cat")=="Node" and e.get("args",{}).get("provider")]
            counts=collections.Counter(e["args"]["provider"] for e in events)
            assert counts["CUDAExecutionProvider"]>0, (label,counts)
            heavy={"Conv","ConvTranspose","FusedConv","MatMul","Gemm"}
            assert not any(e["args"]["provider"]!="CUDAExecutionProvider" and e["args"].get("op_name") in heavy for e in events),label
            profiles[label]=dict(counts)
            print(label,dict(counts),flush=True)
    assert set(profiles)=={"encoder","rvq","decoder","reference"},profiles
    print("DAC44_CUDA_PLACEMENT_PASS=1")
