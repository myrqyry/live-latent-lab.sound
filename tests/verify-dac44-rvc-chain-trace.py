#!/usr/bin/env python3
"""Verify a retired native chain's actual hop coverage and host overlap."""
import argparse,json,math,re
from pathlib import Path
from dac44_child_trace import decode,join_spans,parent_spans,encoder_reused,overlap_intervals
from rvc_mixed_trace import distribution, triple_overlap

def require(ok,message):
    if not ok:raise ValueError(message)

def qualify(log,child,sight=False):
    require(re.findall(r"NATIVE_CHAIN_PASS=(\d+)",log)==["1"],"chain did not pass")
    require(re.findall(r"NATIVE_CHAIN_ORDER packets=(\d+) errors=(\d+) pass=(\d+)",log) and len(re.findall(r"NATIVE_CHAIN_ORDER packets=\d+ errors=0 pass=1",log))==1,"callback order")
    windows=re.findall(r"NATIVE_CHAIN_TRACE_WINDOW dac_begin=(\d+) dac_end=(\d+) rvc_begin=(\d+) rvc_end=(\d+)",log)
    require(len(windows)==1,"missing or duplicate stress window")
    db,de,rb,re_=map(int,windows[0])
    require(0<=db<de and 0<=rb<re_,"invalid stress window")
    dac=parent_spans(log)
    rv=[(int(i),int(t),float(ms)) for i,t,ms in re.findall(r"RVC_HOP_TRACE hop=(\d+) finished_ns=(\d+) ms=([\d.]+)",log)]
    dp=[(int(i),float(ms)) for i,ms in re.findall(r"DAC_HOP_TRACE hop=(\d+) finished_ns=\d+ ms=([\d.]+)",log)]
    for kind,rows,last in (("DAC",dac,de),("RVC",rv,re_)):
        require(re.findall(kind+r"_HOP_TRACE_END count=(\d+) dropped=(\d+)",log)==[(str(len(rows)),"0")] and len(rows)>=last,"incomplete "+kind+" lifetime trace")
    require([x["hop"] for x in dac]==list(range(1,len(dac)+1)),"DAC hop order")
    require([x[0] for x in rv]==list(range(1,len(rv)+1)),"RVC hop order")
    require([x[0] for x in dp]==list(range(1,len(dac)+1)),"DAC duration coverage")
    require(all(math.isfinite(x[2]) and x[2]>0 and x[1]>0 for x in rv) and all(a[1]<b[1] for a,b in zip(rv,rv[1:])),"invalid RVC times")
    require(all(math.isfinite(x[1]) and x[1]>0 for x in dp),"invalid DAC times")
    rows=join_spans(dac,decode(child));reused=encoder_reused(child)
    selected=[x for x in rows if db<x["hop"]<=de]
    voice=[x for x in rv if rb<x[0]<=re_]
    require(len(selected)==de-db and len(voice)==re_-rb,"incomplete stress window")
    reuse=sum(x["sequence"] in reused for x in selected)
    require(reuse==len(selected),"unexpected DAC encoder reseed")
    # RVC interval start reconstructed from measured whole-hop duration.
    # Both interval series are from individual sequential host workers.
    overlap=overlap_intervals([(x["request_ns"],x["reply_ns"]) for x in selected],
                             [(t-round(ms*1e6),t) for _,t,ms in voice])
    require(bool(overlap),"no observed host processing overlap")
    result=dict(dac_processing=distribution([ms for i,ms in dp if db<i<=de]),
                rvc_processing=distribution([ms for _,_,ms in voice]),
                dac_child=distribution([x["child_compute_ms"] for x in selected]),
                dac_reuse=reuse,overlap_host_ms=sum(b-a for a,b in overlap)/1e6)
    if sight:
        warm=re.findall(r"NATIVE_CHAIN_SIGHT_WARM centers=([0-9.]+)/([0-9.]+) moved=([0-9.]+)/([0-9.]+) gpu=(\d+)/(\d+) pairs=(\d+)/(\d+) pass=1",log)
        require(len(warm)==1,"missing or invalid pair of warm matte snapshots")
        a,b,c,d=map(float,warm[0][:4])
        require(all(0<=v<=1 for v in (a,b,c,d)) and b>a+.02 and c>a+.02 and d<b-.02 and all(int(v)>0 for v in warm[0][4:]),"invalid warm matte positions or warp evidence")
        begin=re.findall(r"NATIVE_CHAIN_SIGHT_BEGIN ns=(\d+)",log)
        end=re.findall(r"NATIVE_CHAIN_SIGHT_END ns=(\d+)",log)
        require(len(begin)==len(end)==1 and int(begin[0])<int(end[0]),"invalid Sight stress window")
        require(len(re.findall(r"NATIVE_CHAIN_SIGHT_STRESS .*pass=1",log))==1,"Sight stress failed")
        result.update(triple_overlap(log,voice,selected,int(begin[0]),int(end[0])))
        require(result["rvc_hops_touching_triple"]>0,"no actual three-workload host overlap")
    return result

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("log",type=Path);p.add_argument("child",type=Path)
    p.add_argument("--sight",action="store_true",help="Require real dual Sight motion and overlapping host processing")
    a=p.parse_args()
    require("-compact-shared-partial-crop.bin" in a.child.name,"wrong child mode")
    print(json.dumps(qualify(a.log.read_text(),a.child.read_bytes(),a.sight),indent=2))
