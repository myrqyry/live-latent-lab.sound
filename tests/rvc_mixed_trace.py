"""Validate full retired worker trace and coverage of a measured motion interval."""
import math,re

def distribution(values):
    values=sorted(values)
    if not values:raise ValueError("empty timing distribution")
    return dict(count=len(values),**{f"p{p}_ms":values[math.ceil(p*len(values)/100)-1] for p in (50,95,99)},max_ms=values[-1])

def qualify(log,expected,start,stop,seconds):
    windows=re.findall(r"RVC_STRESS_TRACE_WINDOW begin=(\d+) end=(\d+)",log)
    endings=re.findall(r"RVC_HOP_TRACE_END count=(\d+) dropped=(\d+)",log)
    rows=[(int(i),int(t),float(ms)) for i,t,ms in re.findall(r"RVC_HOP_TRACE hop=(\d+) finished_ns=(\d+) ms=([\d.]+)",log)]
    if len(windows)!=1 or len(endings)!=1 or tuple(map(int,endings[0]))!=(len(rows),0):
        raise ValueError("missing or dropped RVC trace")
    a,b=map(int,windows[0])
    if b-a!=expected or not rows or [r[0] for r in rows]!=list(range(1,len(rows)+1)):
        raise ValueError("noncontiguous RVC lifetime or stress hop IDs")
    if any(not math.isfinite(r[2]) or r[2]<0 or r[1]<=0 for r in rows) or any(x[1]>=y[1] for x,y in zip(rows,rows[1:])):
        raise ValueError("invalid RVC processing timestamps")
    selected=[r for r in rows if a<r[0]<=b]
    if len(selected)!=expected:raise ValueError("incomplete RVC stress trace")
    during=[r for r in selected if start<=r[1]<=stop]
    span=(during[-1][1]-during[0][1])/1e9 if len(during)>1 else 0
    if len(during)<seconds*5 or span<seconds-2 or not (selected[0][1]<=start+300000000 and selected[-1][1]>=stop-300000000):
        raise ValueError("insufficient RVC coverage of motion interval")
    return dict(stress_hops=distribution([r[2] for r in selected]),motion_hops=distribution([r[2] for r in during]),overlap_seconds=span,rows=during)

def union(intervals):
    merged=[]
    for a,b in sorted(intervals):
        if b<=a:continue
        if merged and a<=merged[-1][1]:merged[-1]=(merged[-1][0],max(b,merged[-1][1]))
        else:merged.append((a,b))
    return merged

def triple_overlap(video,rvc,dac,start,stop):
    from dac44_child_trace import overlap_intervals
    streams={}
    for sid,gen,a,b in re.findall(r"SIGHT_MOTION_TRACE stream=(\d+) generation=(\d+) start_ns=(\d+) end_ns=(\d+)",video):
        a,b=int(a),int(b)
        if a<=0 or a>=b:raise ValueError("invalid motion interval")
        streams.setdefault(int(sid),[]).append((a,b))
    ends=re.findall(r"SIGHT_MOTION_TRACE_END stream=(\d+) count=(\d+) dropped=(\d+)",video)
    if len(ends)!=2 or len(streams)!=2 or len({int(s) for s,_,_ in ends})!=2 or any(int(d) or len(streams.get(int(s),[]))!=int(n) for s,n,d in ends):
        raise ValueError("missing or dropped Sight motion trace")
    def clipped(intervals):return union((max(a,start),min(b,stop)) for a,b in intervals)
    vision=clipped([x for rows in streams.values() for x in rows])
    audio=clipped([(x["request_ns"],x["reply_ns"]) for x in dac])
    voice=[(max(start,t-round(ms*1e6)),min(stop,t)) for _,t,ms in rvc]
    both=overlap_intervals(vision,audio)
    triple=overlap_intervals(both,union(voice))
    return dict(motion_intervals_per_stream=[len(v) for v in streams.values()],
                triple_host_overlap_ms=sum(b-a for a,b in triple)/1e6,
                rvc_hops_touching_triple=sum(any(a<y and b>x for x,y in triple) for a,b in voice))
