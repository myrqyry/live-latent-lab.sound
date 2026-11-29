"""Real private native worker, fixed geometry, codebook control and rejection."""
import socket,struct,subprocess,sys,math,time,os
from array import array
magic=0x44414331
n=17920
def take(sock,n):
    out=b""
    while len(out)<n:
        b=sock.recv(n-len(out))
        if not b:raise RuntimeError("Unexpected EOF")
        out+=b
    return out
a,b=socket.socketpair()
proc=subprocess.Popen([sys.argv[1],sys.argv[2],"vulkan"],stdin=b,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
b.close();a.settimeout(30)
try:
    pcm=array("f",(.18*math.sin(i*2*math.pi*220/48000)+.08*math.sin(i*2*math.pi*440/48000) for i in range(n)))
    def run(seq,q):
        start=time.monotonic()
        a.sendall(struct.pack("<IIII",magic,seq,n,q)+pcm.tobytes())
        assert struct.unpack("<IIII",take(a,16))==(magic,seq,0,n)
        out=array("f");out.frombytes(take(a,n*4))
        assert all(math.isfinite(x) and abs(x)<=1 for x in out) and max(map(abs,out))>.01
        return out,time.monotonic()-start
    first,_=run(1,2);second,t=run(2,2)
    one,t1=run(3,1)
    assert sum((x-y)**2 for x,y in zip(first,one))/n>1e-7
    assert t<.106667 and t1<.106667
    print(f"DAC_NATIVE_PASS=1 q2_ms={t*1000:.2f} q1_ms={t1*1000:.2f} different_codebooks=1",flush=True)
    a.sendall(struct.pack("<IIII",magic,4,n+1,2))
    assert a.recv(1)==b"" and proc.wait(timeout=3)!=0
finally:
    a.close()
    if proc.poll() is None:proc.kill();proc.wait()
