"""Bounded trusted-local tensor stream bridge; no PyTorch dependency."""
import json,math,re,resource,subprocess,tempfile
from pathlib import Path
import numpy as np
LIMIT=512*1024**2

def parse_weights(f):
    def line():
        b=f.readline(65537)
        if not b.endswith(b'\n') or len(b)>65536:raise ValueError('Invalid weight stream line')
        return b[:-1]
    if line()!=b'RVCW1':raise ValueError('Invalid weight stream magic')
    m=json.loads(line())
    if not isinstance(m,dict) or m.get('version')!='v2' or m.get('f0')!=1 or not isinstance(m.get('config'),list) or not 3<=len(m['config'])<=64 or type(m.get('count')) is not int or not 0<m['count']<=4096:
        raise ValueError('Invalid checkpoint metadata')
    weights={};total=0
    for _ in range(m['count']):
        record=json.loads(line())
        if not isinstance(record,list) or len(record)!=2:raise ValueError('Invalid weight record')
        key,shape=record
        if not isinstance(key,str) or not re.fullmatch(r'[A-Za-z0-9_.]{1,256}',key) or key in weights or not isinstance(shape,list) or len(shape)>8 or not all(type(d) is int and 0<d<=134217728 for d in shape):
            raise ValueError('Invalid weight name/shape')
        count=math.prod(shape);size=count*4
        if size>LIMIT-total:raise ValueError('Expanded weight limit')
        data=f.read(size)
        if len(data)!=size:raise ValueError('Truncated weight data')
        v=np.frombuffer(data,dtype='<f4').reshape(shape)
        if not np.isfinite(v).all():raise ValueError('Nonfinite weight')
        weights[key]=v;total+=size
    if line()!=b'END' or f.read(1):raise ValueError('Trailing weight data')
    return dict(version='v2',f0=1,config=m['config'],weight=weights)

def load_checkpoint(checkpoint,helper):
    checkpoint=Path(checkpoint).resolve(strict=True);helper=Path(helper).resolve(strict=True)
    if not checkpoint.is_file() or not 0<checkpoint.stat().st_size<=LIMIT:raise ValueError('Invalid checkpoint size')
    def limits():
        resource.setrlimit(resource.RLIMIT_AS,(2*1024**3,)*2)
        resource.setrlimit(resource.RLIMIT_CPU,(30,30))
        resource.setrlimit(resource.RLIMIT_FSIZE,(LIMIT+1024**2,)*2)
        resource.setrlimit(resource.RLIMIT_CORE,(0,0))
    with tempfile.TemporaryFile() as stream:
        subprocess.run([str(helper),str(checkpoint)],stdout=stream,check=True,timeout=45,preexec_fn=limits)
        stream.seek(0)
        return parse_weights(stream)

def weight_norm(v,g):
    if v.ndim<1 or g.shape!=(v.shape[0],)+(1,)*(v.ndim-1):raise ValueError('Invalid weight norm geometry')
    n=np.sqrt(np.sum(v.reshape(v.shape[0],-1)**2,axis=1,dtype=np.float32)).reshape(g.shape)
    if not np.isfinite(n).all() or np.any(n==0):raise ValueError('Invalid weight norm')
    return v*(g/n)
