"""Correlate retired stage mappings with native transport rows."""
import struct,re
from pathlib import Path
STAGES=('input','pitch','prepare','content','features','encoder','slice','decoder','output')
def summarize(root,transport):
    result={'complete':False,'published':0,'unpublished':0,'rows':[],'errors':[]}
    expected={(r['pid'],r['sequence']):r for r in transport['rows']}
    seen=set()
    for p in Path(root).glob('rvc-stage-*.bin'):
        m=re.fullmatch(r'rvc-stage-(\d+)\.bin',p.name)
        if not m:continue
        pid=int(m[1]);raw=p.read_bytes()
        if len(raw)!=24+2048*328:
            result['errors'].append('size: '+p.name);continue
        magic,n,dropped=struct.unpack_from('=3Q',raw)
        if magic!=0x5256435354473031 or n>2048 or dropped:
            result['errors'].append('header/capacity: '+p.name);continue
        prior=0
        for j in range(n):
            seq,*data=struct.unpack_from('=41Q',raw,24+j*328)
            key=(pid,seq);w,c,v,i=[data[k:k+10] for k in range(0,40,10)]
            if seq<=prior or key in seen or key not in expected or not all(w) or not all(c) or any(a!=sorted(a) for a in (w,c,v,i)):
                result['errors'].append(f'invalid or unmatched row {pid}/{seq}');continue
            prior=seq;seen.add(key);ref=expected[key]
            if w[-1]-w[0]>ref['inference_wall_ns']:
                result['errors'].append(f'outside inference {pid}/{seq}');continue
            stages={name:dict(wall_ns=w[k+1]-w[k],cpu_ns=c[k+1]-c[k],voluntary=v[k+1]-v[k],involuntary=i[k+1]-i[k]) for k,name in enumerate(STAGES)}
            result['rows'].append(dict(pid=pid,sequence=seq,published=ref['published'],stages=stages))
            result['published' if ref['published'] else 'unpublished']+=1
    result['complete']=bool(expected) and seen==set(expected) and not result['errors'] and not transport['partial'] and not transport['unmatched']
    return result
