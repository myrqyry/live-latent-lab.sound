#!/usr/bin/env python3
"""Compare a new template import with an independently exported actual checkpoint."""
import argparse, subprocess, sys, time
from pathlib import Path
import onnx
from onnx import numpy_helper
import numpy as np
p=argparse.ArgumentParser()
for name in ('template','checkpoint','reference','output'):p.add_argument('--'+name,type=Path,required=True)
a=p.parse_args()
t=time.perf_counter()
subprocess.run([sys.executable,str(Path(__file__).with_name('import-rvc-template.py')),'--template',str(a.template),'--checkpoint',str(a.checkpoint),'--output',str(a.output)],check=True)
elapsed=time.perf_counter()-t
for name in ('voice.enc.onnx','voice.dec.onnx'):
 x,y=(onnx.load(str(r/name)) for r in (a.output,a.reference))
 X={i.name:i for i in x.graph.initializer};Y={i.name:i for i in y.graph.initializer}
 assert X.keys()==Y.keys()
 assert all(np.array_equal(numpy_helper.to_array(X[k]),numpy_helper.to_array(Y[k])) for k in X)
 del x.graph.initializer[:];del y.graph.initializer[:]
 assert x.SerializeToString()==y.SerializeToString(),name
 print(name,len(X),'exact weight and graph parity',flush=True)
assert (a.output/'voice.json').read_text()==(a.reference/'voice.json').read_text()
print('RVC_TEMPLATE_EXACT_PASS seconds=',elapsed,flush=True)
