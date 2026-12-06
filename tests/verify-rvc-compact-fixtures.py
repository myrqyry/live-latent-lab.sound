"""Synthetic compact reader tests: exact, lossy, overflow and sparse retrieval."""
import argparse,struct,subprocess,tempfile
from pathlib import Path
import numpy as np
p=argparse.ArgumentParser();p.add_argument('--test',type=Path,required=True);p.add_argument('--bench',type=Path,required=True);a=p.parse_args()
def fixture(value,late=False):
    def header(n):return struct.pack('<IQQQBI',768,n,0,0,1,1)
    counts=[8,8] if late else [8,2];b=b'IwFl'+header(sum(counts))+struct.pack('<QQ',2,1)
    b+=b'IxF2'+header(2)+struct.pack('<Q',1536)+np.repeat(np.array([0,10],'<f4'),768).tobytes()
    b+=bytes(9)+b'ilar'+struct.pack('<QQ',2,3072)+b'full'+struct.pack('<Q',2)+struct.pack('<QQ',*counts)
    b+=np.repeat(np.array([0,0,1 if late else value,2,3,4,5,6],'<f4'),768).tobytes()+struct.pack('<8Q',*range(8))
    tail=[10,11,value,12,13,14,15,16] if late else [10,11]
    b+=np.repeat(np.array(tail,'<f4'),768).tobytes()+struct.pack('<'+'Q'*len(tail),*range(8,8+len(tail)))
    return b
with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp);idx=root/'index';q=root/'queries'
    idx.write_bytes(fixture(1));subprocess.run([str(a.test),str(idx)],check=True)
    np.repeat(np.array([0,.25,10]*19+[0,10],'<f4'),768).tofile(q)
    subprocess.run([str(a.bench),str(idx),str(q)],check=True)
    for value in (1.0001,65505.,70000.,1e-40):
        idx.write_bytes(fixture(value))
        subprocess.run([str(a.test),str(idx),'reject'],check=True)
    idx.write_bytes(fixture(10.0001,late=True))
    subprocess.run([str(a.test),str(idx),'reject'],check=True)
print('RVC_COMPACT_FIXTURES PASS')
