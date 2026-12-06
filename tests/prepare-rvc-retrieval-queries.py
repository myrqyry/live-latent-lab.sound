"""Produce real 59-row feature batches from the trusted local ContentVec graph."""
import argparse
from pathlib import Path
import numpy as np
import onnxruntime as ort
import soundfile as sf
p=argparse.ArgumentParser()
for n in ('hubert','speech','output'):p.add_argument('--'+n,type=Path,required=True)
a=p.parse_args()
x,sr=sf.read(a.speech,dtype='float32')
assert sr==16000 and x.ndim==1 and len(x)>=19200
so=ort.SessionOptions();so.intra_op_num_threads=2;so.inter_op_num_threads=1
s=ort.InferenceSession(str(a.hubert),so,providers=['CPUExecutionProvider'])
batches=[]
for i in np.linspace(0,len(x)-19200,16,dtype=int):
    y=s.run(['features'],{'input_values':x[i:i+19200][None]})[0]
    assert y.shape==(1,59,768) and np.isfinite(y).all()
    batches.append(y[0])
with a.output.open('xb') as f:np.concatenate(batches).astype('<f4').tofile(f)
