import struct,tempfile
from pathlib import Path
from rvc_stage_summary import summarize
with tempfile.TemporaryDirectory() as d:
    p=Path(d)/'rvc-stage-123.bin'
    def write(wall,cpu,vol,inv,dropped=0):
        p.write_bytes(struct.pack('=3Q',0x5256435354473031,1,dropped)+struct.pack('=41Q',7,*wall,*cpu,*vol,*inv)+bytes(2047*328))
    w=list(range(100,200,10));c=list(range(1,11));v=[0]*10;i=[0]*9+[1]
    transport={'rows':[{'pid':123,'sequence':7,'published':True,'inference_wall_ns':100,'inference_thread_cpu_ns':10}],'paired':1,'partial':0,'unmatched':0}
    write(w,c,v,i)
    r=summarize(p.parent,transport)
    assert r['complete'] and r['published']==1 and r['rows'][0]['stages']['output']['involuntary']==1
    write(w[:-1]+[0],c,v,i);assert not summarize(p.parent,transport)['complete']
    write(w,c,v,i,1);assert not summarize(p.parent,transport)['complete']
    write(w,c,v,i)
    transport['rows'][0]['sequence']=8
    assert not summarize(p.parent,transport)['complete']
print('RVC_STAGE_SUMMARY PASS')
