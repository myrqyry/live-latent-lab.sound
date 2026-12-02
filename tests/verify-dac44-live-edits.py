#!/usr/bin/env python3
"""Real isolated DAC44 worker: frozen phase, morph endpoints, recapture, rejection."""
import array
import math
import socket
import struct
import subprocess
import sys
import time

MAGIC = 0x44414334
N = 36*512
a,b=socket.socketpair()
proc=subprocess.Popen([sys.argv[1],sys.argv[2],"cuda"],stdin=b,stdout=subprocess.DEVNULL)
b.close()
a.settimeout(40)
def take(n):
    out=bytearray()
    while len(out)<n:
        data=a.recv(n-len(out))
        if not data:raise RuntimeError("Unexpected EOF")
        out.extend(data)
    return bytes(out)
def tone(hz):
    x=array.array("f",(.18*math.sin(2*math.pi*hz*i/44100)+.07*math.sin(4*math.pi*hz*i/44100) for i in range(N)))
    return x.tobytes()
def run(seq,pcm,quality=900,mode=0,length=4,amount=100):
    start=time.monotonic()
    a.sendall(struct.pack("<7I",MAGIC,seq,N,quality,mode,length,amount)+pcm)
    assert struct.unpack("<4I",take(16))==(MAGIC,seq,0,N)
    raw=take(N*4)
    v=array.array("f");v.frombytes(raw)
    assert all(math.isfinite(x) and abs(x)<=1 for x in v)
    return raw,v,(time.monotonic()-start)*1000
def error(a,b):
    return sum((x-y)**2 for x,y in zip(a,b))/len(a)
try:
    x,y=tone(220),tone(330)
    live_x=run(1,x)
    live_y=run(2,y)
    f1=run(3,x,mode=1)
    f2=run(4,y,mode=1)
    # Length four divides eight-frame window advance. Identical frozen tensor
    # must decode identically despite different live input.
    assert f1[0]==f2[0]
    midpoint=run(5,y,mode=1,amount=50)
    zero=run(6,y,mode=1,amount=0)
    assert zero[0]==live_y[0]
    assert error(midpoint[1],live_y[1])>1e-6 and error(midpoint[1],f2[1])>1e-6
    pcm_mid=[.5*(a+b) for a,b in zip(live_y[1],f2[1])]
    assert error(midpoint[1],pcm_mid)>1e-6
    ordinary=run(7,y)
    assert ordinary[0]==live_y[0]
    recapture=run(8,y,mode=1)
    assert error(recapture[1],f1[1])>1e-6
    low=run(9,y,quality=250)
    assert error(low[1],live_y[1])>1e-6
    a.sendall(struct.pack("<7I",MAGIC,10,N,251,0,4,100))
    assert a.recv(1)==b"" and proc.wait(timeout=5)!=0
    print(f"DAC44_LIVE_EDIT_PASS=1 frozen_exact=1 zero_identity=1 midpoint_vs_pcm={error(midpoint[1],pcm_mid):.8g} recapture_mse={error(recapture[1],f1[1]):.8g}",flush=True)
finally:
    a.close()
    if proc.poll() is None:proc.kill();proc.wait()
