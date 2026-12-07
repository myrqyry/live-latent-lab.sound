"""Real RVC/Longpipe overlap probe; owns only its two isolated process groups."""
import argparse, os, re, signal, subprocess, tempfile, threading, time, json
from pathlib import Path
from rvc_hop_summary import summarize
from rvc_stage_summary import summarize as summarize_stages
from rvc_timing_summary import summarize as summarize_transport, qualified as qualify_transport
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--workspace',type=Path,required=True)
p.add_argument('--rvc-probe',type=Path,required=True)
p.add_argument('--rvc-worker',type=Path,required=True)
p.add_argument('--rvc-library',type=Path)
adapter=p.add_mutually_exclusive_group(required=True)
adapter.add_argument('--sound-module',type=Path,help='Explicit legacy OBS adapter module from the canonical build or installation')
adapter.add_argument('--streaming-module',type=Path,help='Use explicit streaming OBS adapter build and its probe')
p.add_argument('--rvc-model',type=Path,required=True)
p.add_argument('--rvc-fixture',type=Path,required=True)
p.add_argument('--sight-runtime',type=Path,required=True)
p.add_argument('--seconds',type=int,default=25,choices=range(15,61),metavar='15..60')
p.add_argument('--stage-trace',action='store_true',help='Require paired native neural stage timing')
p.add_argument('--transport-trace',action='store_true',help='Collect private paired host/native child timing files')
p.add_argument('--hop-trace',action='store_true',help='Require complete per-hop stress timing; no sampled-tail inference')
p.add_argument('--adaptive',action='store_true',help='Enable the existing cooperative audio-pressure protocol in both processes')
p.add_argument('--phase',choices=('baseline','mixed'),default='mixed')
a=p.parse_args()
if a.stage_trace:a.transport_trace=True
if not a.streaming_module and not a.rvc_library:p.error('--rvc-library is required for the legacy adapter')
if (a.hop_trace or a.transport_trace) and not a.streaming_module:p.error('timing traces require the streaming adapter')
loam=a.workspace.resolve();sound=loam/'live-latent-lab-sound-public';sight=loam/'live-latent-lab-sight';models=loam/'.cache/sight-realtime-models'
root=Path(tempfile.mkdtemp(prefix='lll-rvc-sight.'));print('Evidence:',root,flush=True)
lease=root/'lease';lease.mkdir(mode=0o700)
common={**os.environ,'LLL_GPU_INIT_LOCK_DIR':str(lease),'LIBGL_ALWAYS_SOFTWARE':'1','LP_NUM_THREADS':'2','QT_QPA_PLATFORM':'offscreen'}
for k in list(common):
 if k.startswith('SOUND_RVC_') or k.startswith('SIGHT_SMOKE_') or (a.streaming_module and k.startswith('SIGHT_')) or k in ('SOUND_EXPLICIT_RECOVERY_TEST','LLL_GPU_AUDIO_PRIORITY','LLL_GPU_ADAPTIVE_CADENCE'):common.pop(k)
common['LLL_GPU_ADAPTIVE_CADENCE']='1' if a.adaptive else '0'
se={**common,'SOUND_RVC_STRESS_SECONDS':str(a.seconds),'SOUND_RVC_RATE':'48000'}
if a.hop_trace or a.transport_trace:se['SOUND_RVC_STREAM_HOP_TRACE']='1'
if a.transport_trace:
 trace_dir=root/'transport';trace_dir.mkdir(mode=0o700);se['SOUND_RVC_TIMING_TRACE_DIR']=str(trace_dir)
 if a.stage_trace:se['SOUND_RVC_STAGE_TRACE_DIR']=str(trace_dir)
ve={**common,'LD_LIBRARY_PATH':str(a.sight_runtime.resolve())+(':'+os.environ['LD_LIBRARY_PATH'] if os.environ.get('LD_LIBRARY_PATH') else ''),'SIGHT_ONNX_DEVICE':'cuda','SIGHT_SMOKE_EXPECT_ONNX_DEVICE':'cuda','SIGHT_SMOKE_WIDTH':'1280','SIGHT_SMOKE_HEIGHT':'768','SIGHT_SMOKE_EFFECT':'lll.sight.u2net_filter','SIGHT_SMOKE_CUTOUT_MODEL':'2','SIGHT_SMOKE_CUTOUT_SHARED':'1','SIGHT_SMOKE_CUTOUT_STAGE':'1','SIGHT_SMOKE_IMAGE_PLUGIN':'/usr/local/lib/obs-plugins/image-source.so','SIGHT_SMOKE_IMAGE_FILE':str(models/'longpipe-tiers-20261126/xl-fixture.png'),'SIGHT_SMOKE_CUTOUT_FLOW':str(models/'flow-qualification-20261126/xl-flow-landscape.onnx'),'SIGHT_SMOKE_CUTOUT_FLOW_EXPECT':'stationary stabilization','SIGHT_SMOKE_CUTOUT_FLOW_MOVE':str(models/'flow-qualification-20261126/xl-moved.png'),'SIGHT_SMOKE_CUTOUT_MULTI_FLOW':'1','SIGHT_SMOKE_EXPECT_FOREGROUND':'1','SIGHT_SMOKE_HOLD_MS':'1800','SIGHT_LONGPIPE_CUDA_WARP':'1','SIGHT_SMOKE_EXPECT_CUDA_WARP':'1','SIGHT_SMOKE_EXPECT_WARP_DENIAL':'0','SIGHT_LONGPIPE_CUDA_WARP_RESERVE_MIB':'256'}
acmd=['xvfb-run','-a','stdbuf','-oL','-eL',str(a.rvc_probe.resolve()),str(a.sound_module.resolve()) if a.sound_module else '',str(sound/'data'),str(a.rvc_worker.resolve()),str(a.rvc_library.resolve()) if a.rvc_library else '',str(a.rvc_model.resolve()),str(a.rvc_fixture.resolve())]
if a.streaming_module:
 acmd=['xvfb-run','-a','stdbuf','-oL','-eL',str(a.rvc_probe.resolve()),str(a.streaming_module.resolve()),str(sound/'data'),str(a.rvc_worker.resolve()),str(a.rvc_model.resolve()),str(a.rvc_fixture.resolve())]
 ve.update(LD_LIBRARY_PATH=str(a.sight_runtime.resolve()),SIGHT_LONGPIPE_CUDA_WARP_GRAPH='0',SIGHT_LONGPIPE_CUDA_WARP_SMALL='0',SIGHT_LONGPIPE_RESIDENT_CANVAS='0')
vcmd=['xvfb-run','-a','-s','-screen 0 1280x720x24','stdbuf','-oL','-eL',str(sight/'build-verified/sight_obs_effect_render_smoke'),str(sight/'build-verified/live-latent-lab-sight.so'),str(models/'longpipe-tiers-20261126/xl-landscape-fp16-io32.onnx'),str(sight/'data')]
class Run:
 def __init__(self,name,cmd,env):
  self.start=time.monotonic();self.end=None;self.lines=[];self.ready=threading.Event();self.p=subprocess.Popen(cmd,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,start_new_session=True)
  def read():
   with (root/(name+'.log')).open('w') as f:
    for line in self.p.stdout:
     now=time.monotonic();self.lines.append((now,line.rstrip()));f.write(f'{now:.6f} {line}');f.flush()
     if 'RVC_STRESS_READY initial=1' in line:self.ready.set()
  self.reader=threading.Thread(target=read);self.reader.start()
 def finish(self):
  rc=self.p.wait(timeout=100);self.reader.join();self.end=time.monotonic();return rc
 def stop(self):
  if self.p.poll() is None:
   os.killpg(self.p.pid,signal.SIGTERM)
   try:self.p.wait(timeout=10)
   except subprocess.TimeoutExpired:os.killpg(self.p.pid,signal.SIGKILL);self.p.wait()
  self.reader.join(timeout=5)
 def joined(self):return '\n'.join(line for _,line in self.lines)
samples=[];done=threading.Event();runs=[]
def monitor():
 while not done.is_set():
  try:
   vals=subprocess.check_output(['nvidia-smi','--query-gpu=memory.used,utilization.gpu','--format=csv,noheader,nounits','-i','0'],text=True,timeout=3).strip().split(',');samples.append([time.monotonic(),int(vals[0]),int(vals[1])])
  except (ValueError,subprocess.SubprocessError):pass
  done.wait(.25)
t=threading.Thread(target=monitor);t.start()
try:
 ar=Run('audio',acmd,se);runs.append(ar)
 # Wait only for actual wet streaming, not an arbitrary initialization delay.
 deadline=time.monotonic()+60
 while not ar.ready.wait(.2) and ar.p.poll() is None and time.monotonic()<deadline:pass
 vr=None
 if ar.ready.is_set() and a.phase=='mixed':vr=Run('video',vcmd,ve);runs.append(vr)
 arc=ar.finish();vrc=vr.finish() if vr else None
 audio=ar.joined();summary=re.search(r'RVC_STRESS seconds=(\d+) hops=(\d+) retries=(\d+) pass=(\d+)',audio)
 counters=re.search(r'RVC_PIPELINE_COUNTS input=(\d+) underruns=(\d+) overflow=(\d+) gaps=(\d+) last=(\w+)',audio)
 res={'adaptive':a.adaptive,'pressure_publishes':audio.count('Audio pressure published'),'pressure_releases':audio.count('Audio pressure released'),'audio_exit':arc,'video_started':vr is not None,'audio_summary':summary.groups() if summary else None,'pipeline_counts':counters.groups() if counters else None,'gpu_peak_mib':max((s[1] for s in samples),default=None),'audio_samples':re.findall(r'RVC_STRESS_SAMPLE sec=(\d+) status=(\w+) hops=(\d+) ms=([\d.]+) mono=(\d+)',audio)}
 audio_ok=arc==0 and summary is not None and summary.group(4)=='1' and counters is not None and counters.groups()==('0','0','0','0','none')
 if a.hop_trace or a.transport_trace:
  res['hop_distribution']=summarize(audio,int(summary.group(2)) if summary else 0)
  audio_ok=audio_ok and res['hop_distribution']['complete']
 if a.transport_trace:
  try:
   transport=summarize_transport(trace_dir)
   (root/'transport-summary.json').write_text(json.dumps(transport,indent=2))
   ends=re.findall(r'RVC_HOP_TRACE_END count=(\d+) dropped=(\d+)',audio)
   valid=len(ends)==1 and ends[0][1]=='0' and qualify_transport(transport,int(ends[0][0]))
   res['transport_trace']={k:v for k,v in transport.items() if k!='rows'}
   res['transport_trace']['complete']=valid
   if a.stage_trace:
    stages=summarize_stages(trace_dir,transport)
    (root/'stage-summary.json').write_text(json.dumps(stages,indent=2))
    res['stage_trace']={k:v for k,v in stages.items() if k!='rows'}
    res['transport_trace']['complete'] &= stages['complete']
  except (ValueError,OSError) as error:
   res['transport_trace']={'complete':False,'error':str(error)}
  audio_ok=audio_ok and res['transport_trace']['complete']
 video_ok=overlap_ok=a.phase=='baseline'
 if vr:
  v=vr.joined();warp=re.findall(r'SIGHT_WARP_TELEMETRY gpu=(\d+) cpu=(\d+) denials=(\d+) pass=(\d+)',v)
  audio_times=[ts for ts,line in ar.lines if 'RVC_STRESS_SAMPLE' in line]
  matte=[ts for ts,line in vr.lines if 'First real subject matte' in line]
  overlap=[line for ts,line in ar.lines if vr.start<=ts<=vr.end and 'RVC_STRESS_SAMPLE' in line]
  res.update(video_pressure_cap='Audio pressure cadence cap active' in v,video_exit=vrc,video_cuda_sessions=v.count('CUDA session ready'),video_warp_counts=warp,video_output='PASS: actual OBS filter changed rendered pixels' in v,overlap_samples=len(overlap),matte_during_audio=bool(audio_times) and any(audio_times[0]-1<=ts<=audio_times[-1] for ts in matte))
  video_ok=vrc==0 and res['video_cuda_sessions']>=4 and len(warp)>=3 and all(int(g)>0 and c=='0' and d=='0' and ok=='1' for g,c,d,ok in warp) and 'SIGHT_MULTI_FLOW_PASS=1' in v and res['video_output']
  overlap_ok=len(overlap)>=5 and res['matte_during_audio']
 res['pass']=bool(audio_ok and video_ok and overlap_ok)
 print(json.dumps(res),flush=True);(root/'summary.json').write_text(json.dumps({'result':res,'gpu_samples':samples},indent=2));raise SystemExit(0 if res['pass'] else 1)
finally:
 for run in runs:run.stop()
 done.set();t.join()
