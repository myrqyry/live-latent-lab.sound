"""Read retired native-endian Linux timing mappings; no audio data."""
import argparse
import json
import re
import struct
from pathlib import Path
MAGIC=0x52564354494d3031
CAPACITY=2048
def load(path):
    raw=path.read_bytes()
    if len(raw)!=24+CAPACITY*64:raise ValueError(f"Invalid trace size: {path}")
    magic,count,dropped=struct.unpack_from("=3Q",raw)
    if magic!=MAGIC or count>CAPACITY or dropped:raise ValueError(f"Invalid/incomplete capacity: {path}")
    rows={}
    previous=0
    for i in range(count):
        seq,*times,cpu=struct.unpack_from("=8Q",raw,24+i*64)
        present=[t for t in times if t]
        if seq<=previous or not present or times[:len(present)]!=present or present!=sorted(present):
            raise ValueError(f"Invalid sequence or stage order: {path}")
        previous=seq
        rows[seq]=(times,cpu)
    return rows

def summarize(root):
    traces={}
    for p in Path(root).glob("rvc-timing-*.bin"):
        match=re.fullmatch(r"rvc-timing-(host|child)-(\d+)\.bin",p.name)
        if match:
            role,pid=match.groups()
            traces.setdefault(pid,{})[role]=load(p)
    if not traces:raise ValueError("No timing traces")
    result=dict(paired=0,published=0,complete_unpublished=0,partial=0,unmatched=0,rows=[])
    for pid, pair in sorted(traces.items()):
        hosts,children=pair.get("host",{}),pair.get("child",{})
        for seq in sorted(hosts.keys()|children.keys()):
            if seq not in hosts or seq not in children:
                result["unmatched"]+=1;continue
            h,hcpu=hosts[seq];c,ccpu=children[seq]
            result["paired"]+=1
            if not h[4] or not c[5]:
                result["partial"]+=1;continue
            if not h[0]<=c[0]<=c[2]<=c[3]<=h[2] or not c[3]<=h[4]:
                raise ValueError(f"Incompatible cross-process times: {pid}/{seq}")
            key="published" if h[5] else "complete_unpublished"
            result[key]+=1
            result["rows"].append(dict(pid=int(pid),sequence=seq,published=bool(h[5]),
                transport_wall_ns=h[4]-h[0],host_thread_cpu_ns=hcpu,
                inference_wall_ns=c[3]-c[2],inference_thread_cpu_ns=ccpu,
                host_before_inference_ns=c[2]-h[0],host_after_inference_ns=h[4]-c[3],
                host_reply_to_publish_ns=h[5]-h[4] if h[5] else None))
    return result

def qualified(result,expected_published):
    return expected_published>0 and result["published"]==expected_published and not result["partial"] and not result["unmatched"]

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("root",type=Path)
    print(json.dumps(summarize(p.parse_args().root),indent=2))
