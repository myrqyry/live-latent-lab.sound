#!/usr/bin/env python3
"""Deterministic checks for the complete-hop qualification gate."""
from rvc_hop_summary import summarize
log = """RVC_STRESS_TRACE_WINDOW begin=1 end=4
RVC_HOP_TRACE hop=1 finished_ns=100 ms=90.0
RVC_HOP_TRACE hop=2 finished_ns=200 ms=30.0
RVC_HOP_TRACE hop=3 finished_ns=300 ms=110.0
RVC_HOP_TRACE hop=4 finished_ns=400 ms=40.0
RVC_HOP_TRACE_END count=4 dropped=0
"""
r=summarize(log,3)
assert r["complete"] and r["count"]==3 and r["p50_ms"]==40 and r["p99_ms"]==110 and r["at_or_above_100_ms"]==1
for bad in (log.replace("dropped=0","dropped=1"),log.replace("hop=3","hop=2"),log.replace("count=4","count=5"),log.replace("ms=110.0","ms=nan"),log.replace("ms=110.0","ms=1.2.3"),log.replace("finished_ns=300","finished_ns=150"),log.replace("begin=1 end=4","begin=1 end=5")):
    assert not summarize(bad,3)["complete"]
assert not summarize(log,4)["complete"]
assert not summarize("",3)["complete"]
print("RVC_HOP_SUMMARY PASS")
