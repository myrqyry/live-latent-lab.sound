import io,json,struct
import numpy as np
from rvc_native_weights import parse_weights,weight_norm
def bundle(meta,rows):
    b=io.BytesIO()
    b.write(b'RVCW1\n'+json.dumps(meta).encode()+b'\n')
    for key,v in rows:
        b.write(json.dumps([key,list(v.shape)]).encode()+b'\n');b.write(v.astype('<f4').tobytes())
    b.write(b'END\n');b.seek(0);return b
m={'version':'v2','f0':1,'config':[1,2,32000],'count':1}
a=np.arange(6,dtype='f').reshape(2,3)
assert np.array_equal(parse_weights(bundle(m,[('a',a)]))['weight']['a'],a)
for stream in (bundle(m,[('a',a),('a',a)]),bundle(m|{'count':2},[('a',a)]),bundle(m,[('a',a*np.nan)]),io.BytesIO(b'RVCW1\n{}\n'),bundle(m,[('../a',a)])):
    try:parse_weights(stream)
    except ValueError:pass
    else:raise AssertionError('invalid bundle accepted')
assert np.allclose(weight_norm(a,np.ones((2,1),dtype='f')),a/np.linalg.norm(a,axis=1)[:,None])
try:weight_norm(a*0,np.ones((2,1),dtype='f'))
except ValueError:pass
else:raise AssertionError('zero norm accepted')
print('RVC_NATIVE_WEIGHTS PASS')
