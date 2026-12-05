#!/usr/bin/env python3
"""Verify a retired native chain's actual hop coverage and host overlap."""
import argparse,json,math,re
from pathlib import Path
from dac44_child_trace import decode,join_spans,parent_spans,encoder_reused,overlap_intervals
from rvc_mixed_trace import distribution

def require(ok,message):
    if not ok:raise ValueError(message)

def qualify(log,child):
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
    return dict(dac_processing=distribution([ms for i,ms in dp if db<i<=de]),
                rvc_processing=distribution([ms for _,_,ms in voice]),
                dac_child=distribution([x["child_compute_ms"] for x in selected]),
                dac_reuse=reuse,overlap_host_ms=sum(b-a for a,b in overlap)/1e6)

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("log",type=Path);p.add_argument("child",type=Path)
    a=p.parse_args()
    require("-compact-shared-partial-crop.bin" in a.child.name,"wrong child mode")
    print(json.dumps(qualify(a.log.read_text(),a.child.read_bytes()),indent=2))
