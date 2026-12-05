#!/usr/bin/env python3
"""Actual native worker settings command acceptance and failure paths.
Run sequentially with sufficient CUDA headroom; no installed OBS changes.
"""
import argparse
from pathlib import Path
import socket
import struct
import subprocess
p=argparse.ArgumentParser(description=__doc__)
for name in ("retrieval-worker","retrieval-model","ordinary-worker","ordinary-model"):
    p.add_argument("--"+name,type=Path,required=True)
a=p.parse_args()
magic=0x52565331
def exercise(worker,model,requests,expected):
    s,child=socket.socketpair();s.settimeout(45)
    proc=subprocess.Popen([str(worker),str(model)],stdin=child,stdout=subprocess.DEVNULL)
    child.close()
    try:
        for seq,cmd,frames,packed,ack in requests:
            s.sendall(struct.pack("<IIIIi",magic,seq,cmd,frames,packed))
            if ack:
                b=b""
                while len(b)<16:
                    x=s.recv(16-len(b))
                    if not x:raise EOFError("missing control acknowledgement")
                    b+=x
                assert struct.unpack("<IIII",b)==(magic,seq,0,0)
        if expected==0:s.shutdown(socket.SHUT_WR)
        assert proc.wait(timeout=45)==expected
    finally:
        s.close()
        if proc.poll() is None:proc.terminate();proc.wait(timeout=10)
exercise(a.retrieval_worker,a.retrieval_model,[(1,3,0,0,True),(2,3,0,10200,True),(3,2,0,0,True),(4,3,0,5050,True)],0)
exercise(a.retrieval_worker,a.retrieval_model,[(1,3,0,10201,False)],4)
exercise(a.retrieval_worker,a.retrieval_model,[(1,3,1,5050,False)],4)
exercise(a.ordinary_worker,a.ordinary_model,[(1,3,0,5050,False)],4)
print("RVC_CONTROL_WIRE PASS accepted, reset, invalid value, invalid geometry, ordinary helper rejection")
