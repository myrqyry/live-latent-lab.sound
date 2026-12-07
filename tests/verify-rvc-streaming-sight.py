#!/usr/bin/env python3
"""Overlap the actual split ONNX RVC benchmark with the actual Sight Longpipe CUDA probe."""
import argparse, json, os, re, signal, subprocess, tempfile, threading, time, sys
from pathlib import Path
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--workspace',type=Path,required=True);p.add_argument('--models',type=Path,required=True);p.add_argument('--speech',type=Path,required=True);p.add_argument('--sight-runtime',type=Path,required=True);p.add_argument('--hop-ms',type=int,choices=(100,150,250),default=150);p.add_argument('--seconds',type=int,default=25);p.add_argument('--native-worker',type=Path);a=p.parse_args()
if a.native_worker and a.hop_ms!=150:raise ValueError('native worker supports only 150 ms')
if not 25<=a.seconds<=120:raise ValueError('need 25–120 seconds for overlap')
loam=a.workspace.resolve();sight=loam/'live-latent-lab-sight';models=loam/'.cache/sight-realtime-models'
root=Path(tempfile.mkdtemp(prefix='rvc-streaming-sight.',dir=a.models));print('Evidence:',root,flush=True)
lease_context=tempfile.TemporaryDirectory(prefix='rvc-sight-lease.');lease=Path(lease_context.name)
# Do not inherit optional GPU-priority or adaptive-cadence settings: qualify the unprotected engine.
common={k:v for k,v in os.environ.items() if not k.startswith(('SIGHT_','SOUND_RVC_')) and k not in ('LLL_GPU_AUDIO_PRIORITY','LLL_GPU_ADAPTIVE_CADENCE','SOUND_EXPLICIT_RECOVERY_TEST')}
common.update(LLL_GPU_ADAPTIVE_CADENCE='0',LLL_GPU_INIT_LOCK_DIR=str(lease),LIBGL_ALWAYS_SOFTWARE='1',LP_NUM_THREADS='2',QT_QPA_PLATFORM='offscreen',OPENBLAS_NUM_THREADS='1',OMP_NUM_THREADS='2')
ve={**common,'LD_LIBRARY_PATH':str(a.sight_runtime.resolve()),'SIGHT_ONNX_DEVICE':'cuda','SIGHT_SMOKE_EXPECT_ONNX_DEVICE':'cuda','SIGHT_SMOKE_WIDTH':'1280','SIGHT_SMOKE_HEIGHT':'768','SIGHT_SMOKE_EFFECT':'lll.sight.u2net_filter','SIGHT_SMOKE_CUTOUT_MODEL':'2','SIGHT_SMOKE_CUTOUT_SHARED':'1','SIGHT_SMOKE_CUTOUT_STAGE':'1','SIGHT_SMOKE_IMAGE_PLUGIN':'/usr/local/lib/obs-plugins/image-source.so','SIGHT_SMOKE_IMAGE_FILE':str(models/'longpipe-tiers-20261126/xl-fixture.png'),'SIGHT_SMOKE_CUTOUT_FLOW':str(models/'flow-qualification-20261126/xl-flow-landscape.onnx'),'SIGHT_SMOKE_CUTOUT_FLOW_EXPECT':'stationary stabilization','SIGHT_SMOKE_CUTOUT_FLOW_MOVE':str(models/'flow-qualification-20261126/xl-moved.png'),'SIGHT_SMOKE_CUTOUT_MULTI_FLOW':'1','SIGHT_SMOKE_EXPECT_FOREGROUND':'1','SIGHT_SMOKE_HOLD_MS':'1800','SIGHT_LONGPIPE_CUDA_WARP':'1','SIGHT_LONGPIPE_CUDA_WARP_GRAPH':'0','SIGHT_LONGPIPE_CUDA_WARP_SMALL':'0','SIGHT_SMOKE_EXPECT_CUDA_WARP':'1','SIGHT_SMOKE_EXPECT_WARP_DENIAL':'0','SIGHT_LONGPIPE_CUDA_WARP_RESERVE_MIB':'256'}
acmd=[sys.executable,'-u',str(Path(__file__).with_name('verify-rvc-streaming-onnx.py')),'--models',str(a.models),'--speech',str(a.speech),'--pace','--hop-ms',str(a.hop_ms),'--seconds',str(a.seconds),'--label',root.name.replace('.','-')]
if a.native_worker:acmd=[sys.executable,'-u',str(Path(__file__).with_name('verify-rvc-streaming-native.py')),'--worker',str(a.native_worker.resolve()),'--models',str(a.models),'--speech',str(a.speech),'--seconds',str(a.seconds),'--label',root.name.replace('.','-')]
vcmd=['xvfb-run','-a','-s','-screen 0 1280x720x24','stdbuf','-oL','-eL',str(sight/'build-verified/sight_obs_effect_render_smoke'),str(sight/'build-verified/live-latent-lab-sight.so'),str(models/'longpipe-tiers-20261126/xl-landscape-fp16-io32.onnx'),str(sight/'data')]
class Run:
 def __init__(self,name,cmd,env):
  self.ready=threading.Event();self.ready_time=None;self.start=time.monotonic();self.end=None;self.lines=[];self.p=subprocess.Popen(cmd,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,start_new_session=True)
  def read():
   with (root/(name+'.log')).open('w') as f:
    for line in self.p.stdout:
     now=time.monotonic();self.lines.append((now,line.rstrip()));f.write(f'{now:.6f} {line}');f.flush()
     if 'RVC_STREAM_READY' in line or 'RVC_NATIVE_READY' in line:self.ready_time=now;self.ready.set()
  self.reader=threading.Thread(target=read);self.reader.start()
 def finish(self):
  rc=self.p.wait(timeout=150);self.reader.join();self.end=time.monotonic();return rc
 def stop(self):
  if self.p.poll() is None:
   os.killpg(self.p.pid,signal.SIGTERM)
   try:self.p.wait(timeout=10)
   except subprocess.TimeoutExpired:os.killpg(self.p.pid,signal.SIGKILL);self.p.wait()
  self.reader.join(timeout=5)
samples=[];done=threading.Event();runs=[]
def monitor():
 while not done.is_set():
  try:
   vals=subprocess.check_output(['nvidia-smi','--query-gpu=memory.used,utilization.gpu','--format=csv,noheader,nounits','-i','0'],text=True,timeout=3).strip().split(',');samples.append([time.monotonic(),int(vals[0]),int(vals[1])])
  except (ValueError,subprocess.SubprocessError):pass
  done.wait(.25)
t=threading.Thread(target=monitor);t.start()
try:
 ar=Run('audio',acmd,common);runs.append(ar);deadline=time.monotonic()+60
 while not ar.ready.wait(.2) and ar.p.poll() is None and time.monotonic()<deadline:pass
 if not ar.ready.is_set():raise RuntimeError('real audio warmup failed')
 vr=Run('video',vcmd,ve);runs.append(vr);arc=ar.finish();vrc=vr.finish()
 audio=[json.loads(line) for _,line in ar.lines if line.startswith('{')][-1];video='\n'.join(l for _,l in vr.lines)
 warp=re.findall(r'SIGHT_WARP_TELEMETRY gpu=(\d+) cpu=(\d+) denials=(\d+) pass=(\d+)',video);matte=[ts for ts,l in vr.lines if 'First real subject matte' in l];video_ok=vrc==0 and video.count('CUDA session ready')>=4 and len(warp)>=3 and all(int(g)>0 and c=='0' and d=='0' and ok=='1' for g,c,d,ok in warp) and 'SIGHT_MULTI_FLOW_PASS=1' in video and 'PASS: actual OBS filter changed rendered pixels' in video
 overlap=any(ar.ready_time<=ts<=ar.end for ts in matte);res={'audio_exit':arc,'audio':audio,'video_exit':vrc,'video_cuda_sessions':video.count('CUDA session ready'),'video_warp_counts':warp,'matte_during_audio':overlap,'gpu_peak_mib':max((s[1] for s in samples),default=None),'pass':bool(arc==0 and audio['pass'] and video_ok and overlap)};print(json.dumps(res),flush=True);(root/'summary.json').write_text(json.dumps({'result':res,'gpu_samples':samples},indent=2));raise SystemExit(0 if res['pass'] else 1)
finally:
 for run in runs:run.stop()
 done.set();t.join();lease_context.cleanup()
