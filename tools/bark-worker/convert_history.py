"""Convert a local official Bark history NPZ to bounded little-endian tokens."""
import argparse
from pathlib import Path
import struct
import numpy as np
def convert(source):
    if source.stat().st_size>128*1024:raise ValueError('History archive exceeds limit')
    import zipfile
    with zipfile.ZipFile(source) as z:
        if len(z.infolist())!=3 or sum(x.file_size for x in z.infolist())>128*1024:
            raise ValueError('Invalid history archive')
    with np.load(source,allow_pickle=False) as d:
        s,c,f=(d[k] for k in ('semantic_prompt','coarse_prompt','fine_prompt'))
        if s.ndim!=1 or not 1<=s.size<=512 or c.ndim!=2 or f.ndim!=2 or c.shape[0]!=2 or f.shape!=(8,c.shape[1]) or not 1<=c.shape[1]<=1024:
            raise ValueError('Invalid history geometry')
        for a,limit in ((s,10000),(c,1024),(f,1024)):
            if a.dtype.kind not in 'iu' or a.min()<0 or a.max()>=limit:raise ValueError('Invalid token')
        if round(c.shape[1]/s.size,1)!=1.5 or not np.array_equal(c,f[:2]):raise ValueError('History alignment mismatch')
        return struct.pack('<4sII',b'BHP1',s.size,c.shape[1])+s.astype('<u2').tobytes()+f.T.astype('<u2').tobytes()
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('source',type=Path);p.add_argument('destination',type=Path);a=p.parse_args()
    data=convert(a.source)
    with a.destination.open('xb') as f:f.write(data)
