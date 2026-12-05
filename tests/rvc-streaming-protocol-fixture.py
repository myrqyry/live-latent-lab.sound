#!/usr/bin/python3
# Protocol-only fixture for isolated lifecycle/GUI tests; not model inference.
import socket,struct
s=socket.socket(fileno=0)
def read(n):
 b=bytearray()
 while len(b)<n:
  x=s.recv(n-len(b))
  if not x:raise SystemExit(0)
  b.extend(x)
 return b
last=0
while True:
 magic,seq,command,frames,pitch=struct.unpack('<IIIIi',read(20))
 assert magic==0x52565331 and seq==last+1 and -24<=pitch<=24
 last=seq
 if command==1 and frames==2400:read(frames*4);n=6000
 elif command==2 and frames==0 and pitch==0:n=0
 else:raise SystemExit(4)
 try:s.sendall(struct.pack('<IIII',magic,seq,0,n)+struct.pack('<f',.1)*n)
 except BrokenPipeError:break
