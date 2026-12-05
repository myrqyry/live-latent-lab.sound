#!/usr/bin/python3
# Isolated protocol-only helper: warm succeeds; first real hop stalls.
import os,socket,struct,time
s=socket.socket(fileno=0)
def read(n):
 b=b''
 while len(b)<n:
  x=s.recv(n-len(b))
  if not x:raise SystemExit(0)
  b+=x
 return b
for i in range(100):
 magic,seq,frames,rate,*_=struct.unpack('<IIIIifffI',read(36));read(frames*4)
 if i==1 and os.environ.get("SOUND_RVC_FIXTURE_STALL")=="1":time.sleep(2)
 try:s.sendall(struct.pack('<IIII',magic,seq,0,rate)+struct.pack('<f',.1)*rate)
 except BrokenPipeError:break
