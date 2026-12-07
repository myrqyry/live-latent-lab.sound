#!/usr/bin/python3
# Protocol-only fixture for isolated lifecycle/GUI tests; not model inference.
import socket,struct,sys,time,os,fcntl
from pathlib import Path
# Explicit fixture directories distinguish old/new model generations.
label=Path(sys.argv[1]).name if len(sys.argv)>1 else ""
if label=="rvc-fixture-gpu-denied":raise SystemExit(20)
if label=="rvc-fixture-slow":time.sleep(60)
level=-.2 if label=="rvc-fixture-voice-b" else .1
s=socket.socket(fileno=0)
def read(n):
 b=bytearray()
 while len(b)<n:
  x=s.recv(n-len(b))
  if not x:raise SystemExit(0)
  b.extend(x)
 return b
last=0
resets=0
converts=0
while True:
 magic,seq,command,frames,pitch=struct.unpack('<IIIIi',read(20))
 assert magic==0x52565331 and seq==last+1
 last=seq
 if command==1 and frames==2400 and -24<=pitch<=24:
  read(frames*4);n=6000;converts+=1
  if (label=="rvc-fixture-late" and resets==1 or label=="rvc-fixture-late-repeat" and resets>=1) and converts==2:time.sleep(.275)
  if label=="rvc-fixture-pressure" and resets==1 and converts==2:
   time.sleep(.155)
   # Observe the actual shared inode before sending the reply.
   path=Path(os.environ["LLL_GPU_INIT_LOCK_DIR"])/"lll-gpu-audio-pressure-v1.lock"
   with os.fdopen(os.open(path,os.O_CREAT|os.O_RDWR|os.O_CLOEXEC,0o600),"r+b") as f:
    try:
     fcntl.flock(f,fcntl.LOCK_SH|fcntl.LOCK_NB)
     busy=False
    except BlockingIOError:busy=True
    assert busy==(os.environ.get("LLL_GPU_ADAPTIVE_CADENCE","1")=="1")
   time.sleep(.015)
  if label=="rvc-fixture-late-timeout" and resets==1 and converts==2:time.sleep(.4)
 elif command==2 and frames==0 and pitch==0:
  n=0;resets+=1;converts=0
  if label=="rvc-fixture-late":level=.1 if resets==1 else -.2
 elif command==3 and frames==0 and 0<=pitch<=10200 and label=="rvc-fixture-controls":
  level=.002*(pitch//101)+.001*(pitch%101);n=0
 else:raise SystemExit(4)
 try:s.sendall(struct.pack('<IIII',magic,seq,0,n)+struct.pack('<f',level)*n)
 except BrokenPipeError:break
