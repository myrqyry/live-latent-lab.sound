#!/usr/bin/env python3
"""Actual native helper rejects shared arena outside the qualified configuration."""
import argparse,os,socket,subprocess
from pathlib import Path
p=argparse.ArgumentParser(description=__doc__)
p.add_argument("worker",type=Path)
p.add_argument("model_root",type=Path)
a=p.parse_args()
for crop,partial,compact in [(0,0,0),(0,0,1),(1,1,0),(1,0,1),(0,1,1),(0,1,0),(1,0,0)]:
    # No input: incompatible options must fail before session creation.
    left,right=socket.socketpair()
    try:
        env={**os.environ,"SOUND_DAC44_SHARED_ARENA":"1",
             "SOUND_DAC44_LIVE_CROP":str(crop),"SOUND_DAC44_LIVE_ENCODER":str(partial),
             "SOUND_DAC44_COMPACT_ARENA":str(compact)}
        with subprocess.Popen([str(a.worker.resolve()),str(a.model_root.resolve()),"cuda"],
                              stdin=right,stdout=subprocess.DEVNULL,stderr=subprocess.PIPE,env=env) as proc:
            right.close()
            try:
                _,err=proc.communicate(timeout=30)
            except subprocess.TimeoutExpired:
                proc.kill();proc.communicate();raise
            assert proc.returncode!=0 and b"Shared arena requires compact CUDA, live crop and partial encoder" in err,err
            print("REJECTED",crop,partial,compact,proc.returncode,flush=True)
    finally:
        left.close();right.close()
