"""Dependency selection without importing Torch for native setup."""
import importlib.util,sys,tempfile
from pathlib import Path
spec=importlib.util.spec_from_file_location("setup",Path(__file__).with_name("check-rvc-import-setup.py"))
m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)
class NoTorch:
    def find_spec(self,name,*args):
        if name=="torch" or name.startswith("torch."):raise AssertionError("native setup imported Torch")
sys.meta_path.insert(0,NoTorch())
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp)/"helper"
    p.write_text("#!/bin/sh\nprintf 'RVC_NATIVE_CHECKPOINT RVCW1\\n'\n");p.chmod(0o700)
    assert m.dependencies(p) is None
    p.write_text("#!/bin/sh\nprintf 'wrong\\n'\n")
    try:m.dependencies(p)
    except ValueError:pass
    else:raise AssertionError("wrong protocol accepted")
print("RVC_NATIVE_SETUP PASS")
