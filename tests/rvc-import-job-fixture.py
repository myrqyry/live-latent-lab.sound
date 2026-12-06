#!/usr/bin/python3
"""Process lifecycle fixture only; does not import a model."""
import os
from pathlib import Path
import signal
import subprocess
import sys
import time

mode, output = sys.argv[1:3]
out = Path(output)
if mode == "fail":
    print("fixture failure", flush=True)
    sys.exit(3)
if mode in ("cpu-env","cuda-env","cuda-hidden"):
    expected="7" if mode=="cuda-env" else ""
    assert os.environ.get("CUDA_VISIBLE_DEVICES")==expected
    assert "PYTHONPATH" not in os.environ
    print("RVC_ENV_VERIFIED",flush=True);sys.exit(0)
if mode == "check-ok":
    print("RVC_PACKAGE_VERIFIED",flush=True);sys.exit(0)
if mode == "check-fake":
    print("not RVC_PACKAGE_VERIFIED",flush=True);sys.exit(0)
if mode == "false-success":
    sys.exit(0)
if mode == "slow":
    # Prove cancellation reaches descendants even when one ignores SIGTERM.
    child = subprocess.Popen([sys.executable, "-c",
                              "import signal,time;signal.signal(signal.SIGTERM,signal.SIG_IGN);time.sleep(30)"])
    time.sleep(.15)
    out.write_text(str(child.pid))
    time.sleep(30)
    sys.exit(0)
out.mkdir()
(out/"preparation.json").write_text("{}")
(out/"voice.manifest").write_text("fixture")
(out/"retrieval.manifest").write_text("fixture")
print("fixture ok", flush=True)
print("RVC_OBS_IMPORT_READY", out, flush=True)
