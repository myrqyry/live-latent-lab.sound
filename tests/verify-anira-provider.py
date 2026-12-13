"""Reject CUDA on the qualified CPU-only worker, with no socket published."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

worker, fixture = map(Path, sys.argv[1:])
with tempfile.TemporaryDirectory() as directory:
    root = Path(directory)
    model = json.loads(fixture.read_text())
    entry = model["models"][0]
    entry["path"] = str((fixture.parent / entry["path"]).resolve())
    entry["provider"] = "cuda"
    (root / "cuda.model.json").write_text(json.dumps(model))
    contract = fixture.with_name(fixture.name.replace(".model.json", ".contract.json"))
    (root / "cuda.contract.json").write_bytes(contract.read_bytes())
    socket = root / "worker.sock"
    result = subprocess.run(
        [str(worker), "--model", str(root / "cuda.model.json"),
         "--socket", str(socket), "--parent-pid", str(os.getpid())],
        capture_output=True, text=True, timeout=15,
    )
    assert result.returncode != 0 and "CPU only" in result.stderr and not socket.exists(), result
    print("EXPLICIT_CUDA_REJECT_PASS")
