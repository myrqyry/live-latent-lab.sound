"""Real private native worker, fixed geometry, codebook control and rejection."""
import socket,struct,subprocess,sys,math,time,os
from array import array
magic=0x44414333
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
    def run(seq,q,mode=0,amount=0,seed=42,signal=None):
        start=time.monotonic()
        a.sendall(struct.pack("<IIIIIII",magic,seq,n,q,mode,amount,seed)+(pcm if signal is None else signal).tobytes())
        assert struct.unpack("<IIII",take(a,16))==(magic,seq,0,n)
        out=array("f");out.frombytes(take(a,n*4))
        assert all(math.isfinite(x) and abs(x)<=1 for x in out) and max(map(abs,out))>.01
        return out,time.monotonic()-start
    first,_=run(1,2);second,t=run(2,2)
    one,t1=run(3,1)
    assert sum((x-y)**2 for x,y in zip(first,one))/n>1e-7
    assert t<.106667 and t1<.106667
    scatter,ts=run(4,2,1,100)
    hold,th=run(5,2,2,4)
    restored,tr=run(6,2)
    zero,tz=run(7,2,1,0)
    def error(a,b):return sum((x-y)**2 for x,y in zip(a,b))/n
    assert error(first,scatter)>1e-7 and error(first,hold)>1e-7 and error(scatter,hold)>1e-7
    assert error(first,restored)<1e-12 and error(first,zero)<1e-12
    assert max(ts,th,tr,tz)<.106667
    print(f"DAC_NATIVE_PASS=1 q2_ms={t*1000:.2f} q1_ms={t1*1000:.2f} scatter_ms={ts*1000:.2f} hold_ms={th*1000:.2f} different_codebooks=1 scatter_mse={error(first,scatter):.8f} hold_mse={error(first,hold):.8f} restored=1 zero_identity=1",flush=True)
    different=array("f",(.22*math.sin(i*2*math.pi*330/48000) for i in range(n)))
    frozen,tf=run(8,2,3,4)
    frozen_next,tf2=run(9,2,3,4,signal=different)
    live,tl=run(10,2,signal=different)
    recaptured,tc=run(11,2,3,4,signal=different)
    reverse,tv=run(12,2,4,4,signal=different)
    normal,tn=run(13,2,signal=different)
    assert error(frozen,frozen_next)<1e-12
    assert error(frozen,recaptured)>1e-7 and error(live,reverse)>1e-7
    assert error(live,normal)<1e-12
    assert max(tf,tf2,tl,tc,tv,tn)<.106667
    print(f"DAC_TOKEN_PHRASE_PASS=1 frozen_ms={tf2*1000:.2f} reverse_ms={tv*1000:.2f} frozen_identity=1 recaptured=1 reverse_mse={error(live,reverse):.8f} restored=1",flush=True)
    a.sendall(struct.pack("<IIIIIII",magic,14,n,2,3,9,42))
    assert a.recv(1)==b"" and proc.wait(timeout=3)!=0
finally:
    a.close()
    if proc.poll() is None:proc.kill();proc.wait()
