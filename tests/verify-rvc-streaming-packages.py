#!/usr/bin/env python3
"""Actual worker integrity gate, including legacy compatibility, without using a GPU."""
import argparse, subprocess, tempfile
from pathlib import Path
p=argparse.ArgumentParser(description=__doc__);p.add_argument('--worker',type=Path,required=True);p.add_argument('--legacy',type=Path,required=True);p.add_argument('--alternate',type=Path,required=True);a=p.parse_args()
def check(root,expected):
 r=subprocess.run([str(a.worker.resolve()),'--verify-package',str(root)],capture_output=True,text=True,timeout=30);print(root.name,r.returncode,r.stdout.strip(),r.stderr.strip(),flush=True);assert r.returncode==expected
check(a.legacy,0);check(a.alternate,0)
with tempfile.TemporaryDirectory(prefix='rvc-package-negative.') as tmp:
 root=Path(tmp)
 for name in ('hubert.onnx','rmvpe.onnx','voice.enc.onnx','voice.dec.onnx'):(root/name).symlink_to((a.alternate/name).resolve(strict=True))
 manifest=root/'voice.manifest';good=(a.alternate/'voice.manifest').read_text();lines=good.splitlines(keepends=True)
 # No implicit acceptance of arbitrary hashes without the explicit package.
 check(root,22)
 manifest.write_text(good);check(root,0)
 for label,bad in [('digest',lines[0]+('0' if lines[1][0]!='0' else '1')+lines[1][1:]+lines[2]),('profile',good.replace(lines[0].split()[1],'44100',1)),('path',good.replace('voice.enc.onnx','../voice.enc.onnx',1)),('oversize',good+'x'*256)]:
  print('reject',label,flush=True);manifest.write_text(bad);check(root,22)
 manifest.write_text(good);(root/'voice.enc.onnx').unlink();(root/'voice.enc.onnx').symlink_to((a.legacy/'voice.enc.onnx').resolve(strict=True));check(root,22)
print('RVC_PACKAGE_GATE PASS',flush=True)
