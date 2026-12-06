#!/usr/bin/env python3
"""Exercise the native 150 ms CUDA worker over its real private socket."""
import argparse,json,os,socket,struct,subprocess,time
from pathlib import Path
import numpy as np
import soundfile as sf
p=argparse.ArgumentParser(description=__doc__);p.add_argument('--worker',type=Path,required=True);p.add_argument('--models',type=Path,required=True);p.add_argument('--speech',type=Path,required=True);p.add_argument('--seconds',type=int,default=20);p.add_argument('--profile',action='store_true');p.add_argument('--pitch-model',choices=('rmvpe','fcpe'),default='rmvpe');p.add_argument('--label',default='');p.add_argument('--spin-stop',action='store_true',help='Explicitly test ORT internal pool spin-stop');a=p.parse_args()
if a.label and (not a.label.isascii() or not all(c.isalnum() or c in '-_' for c in a.label)):raise ValueError('invalid label')
assert 1<=a.seconds<=120
x,sr=sf.read(str(a.speech),dtype='float32');assert sr==16000 and x.ndim==1 and np.isfinite(x).all()
root=a.models;label=('profile' if a.profile else 'paced')+('-'+a.label if a.label else '');log=root/('native-'+label+'.log');magic=0x52565331
s,child=socket.socketpair();s.settimeout(40);seq=0
env=dict(os.environ);env.pop('RVC_ORT_FORCE_SPIN_STOP',None)
if a.spin_stop:env['RVC_ORT_FORCE_SPIN_STOP']='1'
def worker_cpu(pid):
 # /proc/PID/stat fields 14/15: process user/system CPU ticks, all threads.
 data=Path(f'/proc/{pid}/stat').read_text().rsplit(')',1)[1].split()
 return (int(data[11])+int(data[12]))/os.sysconf('SC_CLK_TCK')
with log.open('w') as err:
 cmd=[str(a.worker),str(root)]+([str(root/'native-ort')] if a.profile else [])
 proc=subprocess.Popen(cmd,stdin=child,stdout=err,stderr=err,env=env);child.close()
 def read(n):
  b=bytearray()
  while len(b)<n:
   block=s.recv(n-len(b))
   if not block:raise EOFError('worker closed; see '+str(log))
   b.extend(block)
  return bytes(b)
 def call(pcm=None,pitch=0):
  global seq
  seq+=1;s.sendall(struct.pack('<IIIIi',magic,seq,2 if pcm is None else 1,0 if pcm is None else 2400,pitch))
  if pcm is not None:s.sendall(np.asarray(pcm,dtype='<f4').tobytes())
  m,k,status,n=struct.unpack('<IIII',read(16));assert (m,k,status,n)==(magic,seq,0,0 if pcm is None else 6000)
  y=np.frombuffer(read(n*4),'<f4').copy();assert np.isfinite(y).all() and (not n or np.max(np.abs(y))<=1);return y
 def chunk(i):return x[(np.arange(2400)+i*2400)%len(x)]
 try:
  for i in range(10):call(chunk(i))
  print('RVC_NATIVE_READY',flush=True);cpu0=worker_cpu(proc.pid);t=time.perf_counter();times=[];outs=[];miss=0;late=[];runs=3 if a.profile else round(a.seconds/.15)
  for i in range(runs):
   release=t+i*.15
   if not a.profile:time.sleep(max(0,release-time.perf_counter()))
   start=time.perf_counter();y=call(chunk(i+10));end=time.perf_counter();times.append((end-start)*1000);outs.append(y)
   if not a.profile:miss+=end>release+.15;late.append(max(0,(start-release)*1000))
  elapsed=time.perf_counter()-t;cpu=worker_cpu(proc.pid)-cpu0
  result=np.concatenate(outs);sf.write(str(root/('native-'+label+'.wav')),result,40000,subtype='FLOAT')
  # Reset the rolling state without unloading resident sessions. Warm again and verify wet speech resumes.
  call();reset_audio=np.concatenate([call(chunk(i)) for i in range(12)][-4:]);reset_ok=float(np.sqrt(np.mean(reset_audio**2)))>.001
  report={'spin_stop':a.spin_stop,'worker_cpu_seconds':cpu,'measurement_wall_seconds':elapsed,'worker_cpu_cores':cpu/elapsed,'hops':runs,'frames':len(result),'p50_ms':float(np.percentile(times,50)),'p95_ms':float(np.percentile(times,95)),'p99_ms':float(np.percentile(times,99)),'max_ms':max(times),'processing_misses':sum(t>=150 for t in times),'scheduled_misses':int(miss) if not a.profile else None,'max_release_late_ms':max(late) if late else None,'rms':float(np.sqrt(np.mean(result**2))),'reset_wet':reset_ok}
  report['pass']=bool(len(result)==runs*6000 and report['rms']>.001 and report['p99_ms']<=100 and not miss and not report['processing_misses'] and reset_ok)
  s.shutdown(socket.SHUT_WR);assert proc.wait(timeout=15)==0
  report["pass"] &= ("RVC_ORT_SPIN_STOP enabled" in log.read_text())==a.spin_stop
  if a.profile:
   heavy={'Conv','ConvTranspose','MatMul','Gemm','GRU','LSTM','Attention','MultiHeadAttention','FusedMatMul','FusedConv','FusedConvTranspose','LayerNormalization','SkipLayerNormalization'};providers={}
   for name in ('hubert',a.pitch_model,'voice.enc','voice.dec'):
    files=sorted(root.glob('native-ort-'+name+'*.json'),key=lambda p:p.stat().st_mtime);assert files
    data=json.loads(files[-1].read_text());cpu=set();gpu=0
    for e in data:
     args=e.get('args',{});ep=args.get('provider');op=args.get('op_name')
     if op in heavy:
      if ep=='CPUExecutionProvider':cpu.add(op)
      elif ep=='CUDAExecutionProvider':gpu+=1
    providers[name]={'cpu_heavy':sorted(cpu),'cuda_heavy':gpu};report['pass']&=not cpu and gpu>0
   report['providers']=providers
  (root/('native-'+label+'.json')).write_text(json.dumps(report,indent=2));print(json.dumps(report),flush=True)
 finally:
  s.close()
  if proc.poll() is None:proc.terminate();proc.wait(timeout=10)
# A malformed command is rejected before its payload is read. Use a fresh worker, not the running OBS plugin.
if not a.profile:
 with log.open('a') as err:
  s,child=socket.socketpair();s.settimeout(40);proc=subprocess.Popen([str(a.worker),str(root)],stdin=child,stdout=err,stderr=err,env=env);child.close()
  try:
   s.sendall(struct.pack('<IIIIi',magic,1,1,2399,0));assert proc.wait(timeout=40)==4;print('RVC_NATIVE_BAD_FRAME_REJECTED=1',flush=True)
  finally:
   s.close()
   if proc.poll() is None:proc.terminate();proc.wait(timeout=10)
raise SystemExit(0 if report['pass'] else 1)
