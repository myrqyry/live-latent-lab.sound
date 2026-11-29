"""Compare actual host-rate PCM with an independently built pre-cache worker."""
from array import array
import math
import socket
import struct
import subprocess
import sys
import time
import statistics

n=17920
magic=0x44414333

class Session:
    def __init__(self, path, model):
        self.sock, peer=socket.socketpair()
        self.proc=subprocess.Popen([path,model,"vulkan"],stdin=peer,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
        peer.close()
        self.sock.settimeout(40)
        self.seq=0
    def read(self,n):
        out=bytearray()
        while len(out)<n:
            b=self.sock.recv(n-len(out))
            if not b:raise RuntimeError("Worker EOF")
            out.extend(b)
        return bytes(out)
    def run(self,pcm,q,mode,amount):
        self.seq+=1
        t=time.monotonic()
        self.sock.sendall(struct.pack("<7I",magic,self.seq,n,q,mode,amount,42)+pcm)
        assert struct.unpack("<4I",self.read(16))==(magic,self.seq,0,n)
        out=self.read(n*4)
        return out,(time.monotonic()-t)*1000
    def close(self):
        self.sock.close()
        self.proc.wait(timeout=5)

old=Session(sys.argv[1],sys.argv[3])
new=Session(sys.argv[2],sys.argv[3])
try:
    inputs=[array("f",(.15*math.sin(2*math.pi*(220+37*j)*i/48000) for i in range(n))).tobytes() for j in range(12)]
    before=[];after=[]
    comparisons=0
    for length in range(2,9):
        for j,pcm in enumerate(inputs):
            a,ms=old.run(pcm,2,3,length)
            b,ns=new.run(pcm,2,3,length)
            assert a==b,(length,j)
            comparisons+=1
            if j>=8:before.append(ms);after.append(ns)
        for q,mode,amount in [(2,0,0),(1,3,length),(2,3,length),(2,4,length),(2,1,50),(2,2,length)]:
            a,_=old.run(inputs[0],q,mode,amount)
            b,_=new.run(inputs[0],q,mode,amount)
            assert a==b,(q,mode,amount)
            comparisons+=1
    print(f"DAC_WORKER_CACHE comparisons={comparisons} equal=1 old_median_ms={statistics.median(before):.4f} new_median_ms={statistics.median(after):.4f}",flush=True)
    # Compare median of paired warmed cache hits; no claim for every request.
    assert statistics.median(after)<statistics.median(before)*.75
    print("DAC_WORKER_CACHE_PASS=1")
finally:
    old.close();new.close()
