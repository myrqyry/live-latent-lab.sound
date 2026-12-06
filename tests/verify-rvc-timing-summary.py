#!/usr/bin/env python3
"""Synthetic transport timestamps, including an abandoned but complete reply."""
import struct,tempfile
from pathlib import Path
from rvc_timing_summary import summarize, qualified
def put(root,role,rows,pid=123,dropped=0):
    header=struct.pack("<3Q",0x52564354494d3031,len(rows),dropped)
    (root/f"rvc-timing-{role}-{pid}.bin").write_bytes(header+b"".join(struct.pack("<8Q",*r) for r in rows)+bytes((2048-len(rows))*64))
with tempfile.TemporaryDirectory() as d:
    root=Path(d)
    put(root,"host",[(1,100,110,290,310,320,330,40),(2,400,410,590,610,620,0,40)])
    put(root,"child",[(1,105,115,120,270,280,300,90),(2,405,415,420,570,580,600,90)])
    r=summarize(root)
    assert r["published"]==1 and r["complete_unpublished"]==1 and r["paired"]==2 and r["partial"]==0
    assert r["rows"][0]["inference_wall_ns"]==150 and r["rows"][0]["inference_thread_cpu_ns"]==90
    assert r["rows"][0]["host_after_inference_ns"]==50
    assert qualified(r,1) and not qualified(r,2)
    # The sender can be descheduled after send() succeeds but before
    # stamping the sent time; the child may already be processing.
    put(root,"host",[(1,100,150,290,310,320,330,40),(2,400,410,590,610,620,0,40)])
    assert qualified(summarize(root),1)
    put(root,"child",[(1,105,115,120,0,0,0,0)])
    r=summarize(root)
    assert r["partial"]==1 and r["unmatched"]==1 and r["published"]==0 and not qualified(r,0)
    put(root,"child",[(1,105,115,120,110,0,0,0)])
    try:summarize(root)
    except ValueError:pass
    else:raise AssertionError("reversed stages accepted")
print("RVC_TIMING_SUMMARY PASS")
