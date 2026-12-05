"""Read a retired native DAC44 helper's bounded Linux x86-64 trace."""
import re
import struct

MAGIC=0x4441435452433031
CAPACITY=2048
STAGES=("header_in","pcm","encoded","latent","decoded","header_sent","reply_sent")

def decode(data):
    base=24+CAPACITY*64
    if len(data) not in (base,base+CAPACITY//8):raise ValueError("wrong child trace size")
    magic,count,dropped=struct.unpack_from("<QQQ",data)
    if magic!=(MAGIC if len(data)==base else MAGIC+1) or count>CAPACITY or dropped:raise ValueError("invalid or overflowed child trace")
    rows={}
    for i in range(count):
        seq,*stamps=struct.unpack_from("<8Q",data,24+i*64)
        if seq!=i+1 or not stamps[0]:raise ValueError("noncontiguous child sequence")
        seen_zero=False
        previous=0
        for t in stamps:
            if not t:seen_zero=True
            elif seen_zero or t<previous:raise ValueError("invalid child stage ordering")
            else:previous=t
        if seen_zero and i+1!=count:raise ValueError("partial nonfinal child record")
        rows[seq]=tuple(stamps)
    return rows

def encoder_reused(data):
    rows=decode(data)
    base=24+CAPACITY*64
    if len(data)==base:return set()
    bits=int.from_bytes(data[base:],"little")
    if bits>>len(rows):raise ValueError("encoder bits outside trace")
    used={i+1 for i in range(len(rows)) if (bits>>i)&1}
    if any(not rows[i][2] for i in used):raise ValueError("uncompleted encoder checkpoint")
    return used

def parent_spans(log):
    keys=("hop","finished_ns","sequence","request_ns","sent_ns","header_ns","reply_ns")
    rows=[dict(zip(keys,map(int,x))) for x in re.findall(
        r"DAC_HOP_TRACE hop=(\d+) finished_ns=(\d+) ms=[\d.]+ sequence=(\d+) request_ns=(\d+) sent_ns=(\d+) header_ns=(\d+) reply_ns=(\d+)",log)]
    for x in rows:
        times=[x[k] for k in ("request_ns","sent_ns","header_ns","reply_ns","finished_ns")]
        if not times[0] or times!=sorted(times):raise ValueError("invalid parent timing")
    if any(b["hop"]!=a["hop"]+1 or b["sequence"]!=a["sequence"]+1 for a,b in zip(rows,rows[1:])):
        raise ValueError("noncontiguous parent trace")
    return rows

def join_spans(parents,children):
    out=[]
    for p in parents:
        c=children.get(p["sequence"])
        # A child can be killed after the parent receives PCM but before
        # its final post-send checkpoint; require stages through header,
        # and do not infer a missing final checkpoint.
        if not c or not c[5] or not p["request_ns"]<=c[0]<=c[4]<=p["header_ns"]:
            raise ValueError("missing or inconsistent completed child request")
        row=dict(p,child_ns=c)
        for key,a,b in (("encode",c[1],c[2]),("latent",c[2],c[3]),("decode",c[3],c[4]),
                        ("child_compute",c[1],c[4]),("request_send",p["request_ns"],p["sent_ns"]),
                        ("header_wait",p["sent_ns"],p["header_ns"]),("reply_pcm",p["header_ns"],p["reply_ns"]),
                        ("before_child_pcm",p["request_ns"],c[1]),("decoded_to_parent_header",c[4],p["header_ns"])):
            row[key+"_ms"]=(b-a)/1e6
        out.append(row)
    return out

def overlap_intervals(a,b):
    """Intersect sorted, disjoint intervals from two individual workers."""
    a=sorted(a);b=sorted(b);i=j=0;out=[]
    while i<len(a) and j<len(b):
        start=max(a[i][0],b[j][0]);end=min(a[i][1],b[j][1])
        if start<end:out.append((start,end))
        if a[i][1]<=b[j][1]:i+=1
        else:j+=1
    return out
