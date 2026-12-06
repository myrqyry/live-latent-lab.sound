"""Validate bounded worker traces against the actual stress hop window."""
import math
import re

def summarize(log, expected):
    windows = re.findall(r"RVC_STRESS_TRACE_WINDOW begin=(\d+) end=(\d+)", log)
    ends = re.findall(r"RVC_HOP_TRACE_END count=(\d+) dropped=(\d+)", log)
    rows = [(int(h), int(ns), float(ms)) for h, ns, ms in re.findall(
        r"RVC_HOP_TRACE hop=(\d+) finished_ns=(\d+) ms=(\d+(?:\.\d+)?)(?=\s|$)", log)]
    invalid = {"complete": False}
    if len(windows)!=1 or len(ends)!=1 or not rows or expected<=0:
        return invalid
    begin,end = map(int,windows[0])
    count,dropped = map(int,ends[0])
    if count!=len(rows) or dropped or end-begin!=expected:
        return invalid
    if any(b[0]!=a[0]+1 or b[1]<a[1] for a,b in zip(rows,rows[1:])):
        return invalid
    selected=[x for x in rows if begin<x[0]<=end]
    if len(selected)!=expected or selected[0][0]!=begin+1 or selected[-1][0]!=end:
        return invalid
    vals=sorted(x[2] for x in selected)
    if any(not math.isfinite(v) or v<0 for v in vals):
        return invalid
    return {"complete":True,"count":len(vals),
            **{f"p{p}_ms":vals[math.ceil(p*len(vals)/100)-1] for p in (50,95,99)},
            "max_ms":vals[-1],"at_or_above_100_ms":sum(v>=100 for v in vals)}
