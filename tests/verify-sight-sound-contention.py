import argparse, os, subprocess, threading, time, re, json, tempfile, signal, math, shutil
from pathlib import Path
from dac44_child_trace import encoder_reused, decode, parent_spans, join_spans, overlap_intervals, STAGES
from rvc_mixed_trace import qualify as qualify_rvc, triple_overlap
parser=argparse.ArgumentParser(description="Measure real DAC44 and Longpipe isolated libobs probes, separately and overlapping.")
parser.add_argument("--workspace",type=Path,required=True,help="Workspace with the existing Sound/Sight repos and local prepared fixtures.")
parser.add_argument("--dac-probe",type=Path,required=True,help="Built verify-dac44-obs with stress-only support.")
parser.add_argument("--sight-runtime",type=Path,required=True,help="Existing ONNX runtime dependency directory.")
parser.add_argument("--phase",choices=("all","sound-alone","sight-alone","mixed","protected","adaptive"),default="all")
parser.add_argument("--resident-canvas",choices=("off","on"),default="off",help="Explicitly select XL resident input and assert observed counters.")
parser.add_argument("--evidence-dir",type=Path,help="Store logs and JSON on a separate drive; lease stays on a private Unix filesystem.")
parser.add_argument("--motion-seconds",type=int,default=0,help="Steady-state dual-filter alternating motion (5-60 seconds); mixed phase only.")
parser.add_argument("--audio-seconds",type=int,default=22)
parser.add_argument("--cold-trace",action="store_true",help="Trace audio-first session construction and first inference.")
parser.add_argument("--load-dwell-ms",type=int,default=0,help="Idle after each model pair loads, before rendering.")
parser.add_argument("--burst-mode",choices=("sync","stagger"),help="Match per-source offered cadence, trace actual concurrent motion and child codec stages.")
parser.add_argument("--dac-decoder",choices=("full","crop"),help="Explicitly verify live decoder mode during sustained mixed workload.")
parser.add_argument("--dac-model-root",type=Path,help="Prepared model root (defaults to existing DAC44 fixture).")
parser.add_argument("--dac-worker",type=Path,help="Explicit isolated candidate DAC44 worker; defaults to the qualified build.")
parser.add_argument("--dac-encoder",choices=("full","partial"),default="full",help="Explicitly select and verify live encoder mode.")
parser.add_argument("--dac-arena",choices=("default","compact","shared"),default="default",help="Select and verify CUDA arena policy.")
parser.add_argument("--rvc-probe",type=Path,help="Optional third workload: real streaming RVC OBS stress probe.")
parser.add_argument("--rvc-module",type=Path)
parser.add_argument("--rvc-worker",type=Path)
parser.add_argument("--rvc-model",type=Path)
parser.add_argument("--rvc-fixture",type=Path)
parser.add_argument("--rvc-seconds",type=int,default=40)
args=parser.parse_args()
rvc_paths=(args.rvc_probe,args.rvc_module,args.rvc_worker,args.rvc_model,args.rvc_fixture)
if any(rvc_paths):
 if not all(rvc_paths) or not args.motion_seconds or not args.dac_decoder or not args.motion_seconds+12<=args.rvc_seconds<=60:
  parser.error("third workload requires all RVC paths, explicit DAC decoder, sustained motion and RVC duration >= motion + 12, <=60")
 if any(not path.exists() for path in rvc_paths):parser.error("missing RVC path")

if args.dac_arena!="default" and not args.dac_decoder:parser.error("nondefault arena comparison requires explicit decoder mode")
if args.dac_arena=="shared" and (args.dac_decoder!="crop" or args.dac_encoder!="partial"):parser.error("shared arena requires crop and partial encoder")
if args.dac_worker and not args.dac_worker.is_file():parser.error("missing DAC44 worker")
if args.dac_encoder=="partial" and (not args.dac_decoder or not args.dac_model_root):parser.error("partial encoder requires explicit decoder and prepared model root")
if args.dac_decoder and not args.motion_seconds:parser.error("decoder comparison requires sustained motion")
if args.dac_decoder=="crop" and not args.dac_model_root:parser.error("crop requires an explicit prepared model root")
if args.burst_mode and not args.motion_seconds:parser.error("burst mode requires sustained motion")
if args.cold_trace and (args.phase!="mixed" or args.motion_seconds):
 parser.error("cold trace requires ordinary mixed phase without motion stress")
if not 0<=args.load_dwell_ms<=5000 or (args.load_dwell_ms and not args.cold_trace):
 parser.error("load dwell requires cold trace and 0-5000 ms")
if args.motion_seconds and (args.phase!="mixed" or not 5<=args.motion_seconds<=60 or args.audio_seconds<args.motion_seconds+4):
 parser.error("motion requires --phase mixed, 5-60 seconds, and audio duration at least motion + 4 seconds")
if not 5<=args.audio_seconds<=120:parser.error("audio duration must be 5-120 seconds")
loam=args.workspace.resolve(); sound=loam/'live-latent-lab-sound-public'; sight=loam/'live-latent-lab-sight'
dac=loam/'.cache/dac44-onnx-c831ed0'; models=loam/'.cache/sight-realtime-models'
if args.evidence_dir:args.evidence_dir.mkdir(parents=True,exist_ok=True)
root=Path(tempfile.mkdtemp(prefix='lll-mixed-workload.',dir=args.evidence_dir)); print('Evidence:',root,flush=True)
lease_dir=tempfile.TemporaryDirectory(prefix='lll-mixed-lease.')
lock=Path(lease_dir.name)
gate=lock/'motion-start'
common={**os.environ,'LLL_GPU_INIT_LOCK_DIR':str(lock),'LIBGL_ALWAYS_SOFTWARE':'1','LP_NUM_THREADS':'2','QT_QPA_PLATFORM':'offscreen'}
# Do not inherit audio-priority mode into the ordinary concurrent baseline.
common.pop('LLL_GPU_AUDIO_PRIORITY',None)
common.pop('LLL_GPU_ADAPTIVE_CADENCE',None)
se={**common,'SOUND_DAC44_STRESS_SECONDS':str(args.audio_seconds),'SOUND_DAC44_STRESS_ONLY':'1'}
for key in ['SOUND_GPU_INIT_LOCK_TEST','SOUND_DAC_HANDOFF_TEST','SOUND_DAC44_IDLE_TEST','SOUND_RECOVERY_PROC_TEST']:se.pop(key,None)
ve={**common,'LD_LIBRARY_PATH':str(args.sight_runtime.resolve())+(':'+os.environ['LD_LIBRARY_PATH'] if os.environ.get('LD_LIBRARY_PATH') else ''),'SIGHT_ONNX_DEVICE':'cuda','SIGHT_SMOKE_EXPECT_ONNX_DEVICE':'cuda','SIGHT_SMOKE_WIDTH':'1280','SIGHT_SMOKE_HEIGHT':'768','SIGHT_SMOKE_EFFECT':'lll.sight.u2net_filter','SIGHT_SMOKE_CUTOUT_MODEL':'2','SIGHT_SMOKE_CUTOUT_SHARED':'1','SIGHT_SMOKE_CUTOUT_STAGE':'1','SIGHT_SMOKE_IMAGE_PLUGIN':'/usr/local/lib/obs-plugins/image-source.so','SIGHT_SMOKE_IMAGE_FILE':str(models/'longpipe-tiers-20261126/xl-fixture.png'),'SIGHT_SMOKE_CUTOUT_FLOW':str(models/'flow-qualification-20261126/xl-flow-landscape.onnx'),'SIGHT_SMOKE_CUTOUT_FLOW_EXPECT':'stationary stabilization','SIGHT_SMOKE_CUTOUT_FLOW_MOVE':str(models/'flow-qualification-20261126/xl-moved.png'),'SIGHT_SMOKE_CUTOUT_MULTI_FLOW':'1','SIGHT_SMOKE_EXPECT_FOREGROUND':'1','SIGHT_SMOKE_HOLD_MS':'1800','SIGHT_LONGPIPE_CUDA_WARP':'1','SIGHT_SMOKE_EXPECT_CUDA_WARP':'1','SIGHT_SMOKE_EXPECT_WARP_DENIAL':'0','SIGHT_LONGPIPE_CUDA_WARP_RESERVE_MIB':'256'}
ve.update(SIGHT_LONGPIPE_RESIDENT_CANVAS='1' if args.resident_canvas=='on' else '0',
          SIGHT_SMOKE_EXPECT_RESIDENT_CANVAS='1' if args.resident_canvas=='on' else '0',
          SIGHT_LONGPIPE_CUDA_WARP_GRAPH='0',SIGHT_LONGPIPE_CUDA_WARP_SMALL='0')
if args.motion_seconds:
 se['SOUND_DAC44_HOP_TRACE']='1'
 ve.update(SIGHT_SMOKE_MOTION_STRESS_SECONDS=str(args.motion_seconds),SIGHT_SMOKE_MOTION_STRESS_GATE=str(gate))
else:
 se.pop('SOUND_DAC44_HOP_TRACE',None)
 for key in ('SIGHT_SMOKE_MOTION_STRESS_SECONDS','SIGHT_SMOKE_MOTION_STRESS_GATE'):ve.pop(key,None)
if args.cold_trace:
 se['SOUND_DAC44_HOP_TRACE']='1'
 ve.update(SIGHT_LONGPIPE_COLD_TRACE='1',SIGHT_SMOKE_COLD_DWELL_MS=str(args.load_dwell_ms))
else:
 for key in ('SIGHT_LONGPIPE_COLD_TRACE','SIGHT_SMOKE_COLD_DWELL_MS'):ve.pop(key,None)
se.pop('SOUND_DAC44_CHILD_TRACE_DIR',None)
se.pop('SOUND_DAC44_LIVE_CROP',None)
se['SOUND_DAC44_LIVE_ENCODER']='1' if args.dac_encoder=='partial' else '0'
se['SOUND_DAC44_COMPACT_ARENA']='1' if args.dac_arena!='default' else '0'
se['SOUND_DAC44_SHARED_ARENA']='1' if args.dac_arena=='shared' else '0'
ve['SIGHT_LONGPIPE_WARP_FALLBACK_TRACE']='1'
if args.dac_decoder:
 se['SOUND_DAC44_LIVE_CROP']='1' if args.dac_decoder=='crop' else '0'
 se['SOUND_DAC44_CHILD_TRACE_DIR']=str(lock)
for key in ('SIGHT_SMOKE_MOTION_BURST','SIGHT_LONGPIPE_MOTION_TRACE'):ve.pop(key,None)
if args.burst_mode:
 se['SOUND_DAC44_CHILD_TRACE_DIR']=str(lock)
 ve.update(SIGHT_SMOKE_MOTION_BURST=args.burst_mode,SIGHT_LONGPIPE_MOTION_TRACE='1')
sound_cmd=['xvfb-run','-a','stdbuf','-oL','-eL',str(args.dac_probe.resolve()),str(dac/'obs-build/live-latent-lab-sound.so'),str(sound/'data'),str(args.dac_worker.resolve() if args.dac_worker else dac/'obs-build/sound-dac44-native'),str(args.dac_model_root.resolve() if args.dac_model_root else dac),str(dac/'speech48.f32')]
sight_cmd=['xvfb-run','-a','-s','-screen 0 1280x720x24','stdbuf','-oL','-eL',str(sight/'build-verified/sight_obs_effect_render_smoke'),str(sight/'build-verified/live-latent-lab-sight.so'),str(models/'longpipe-tiers-20261126/xl-landscape-fp16-io32.onnx'),str(sight/'data')]
rvc_cmd=None
if args.rvc_probe:
 free=int(subprocess.check_output(["nvidia-smi","--query-gpu=memory.free","--format=csv,noheader,nounits","-i","0"],text=True,timeout=3))
 if free<5500:raise SystemExit(f"Triple workload guard: {free} MiB free; need 5500 MiB")
 ve["SIGHT_LONGPIPE_MOTION_TRACE"]="1"
 rvc_env={k:v for k,v in common.items() if not k.startswith(("SOUND_RVC_","SIGHT_SMOKE_")) and k!="SOUND_EXPLICIT_RECOVERY_TEST"}
 rvc_env.update(SOUND_RVC_RATE="48000",SOUND_RVC_STRESS_SECONDS=str(args.rvc_seconds),SOUND_RVC_STREAM_HOP_TRACE="1")
 rvc_cmd=['xvfb-run','-a','stdbuf','-oL','-eL',str(args.rvc_probe.resolve()),str(args.rvc_module.resolve()),str(sound/'data'),str(args.rvc_worker.resolve()),str(args.rvc_model.resolve()),str(args.rvc_fixture.resolve())]
class Run:
 def __init__(self,name,cmd,env):
  self.lines=[];self.ready=threading.Event();self.start=time.monotonic();self.end=None
  self.p=subprocess.Popen(cmd,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,start_new_session=True)
  def reader():
   with (root/(name+'.log')).open('w') as f:
    for l in self.p.stdout:
     t=time.monotonic();self.lines.append((t,l.rstrip()));f.write(f'{t:.6f} {l}');f.flush()
     if 'DAC_STRESS_READY' in l or 'SIGHT_MOTION_STRESS_READY' in l or 'RVC_STRESS_READY initial=1' in l:self.ready.set()
  self.thread=threading.Thread(target=reader);self.thread.start()
 def await_ready(self,seconds):
  until=time.monotonic()+seconds
  while time.monotonic()<until:
   if self.ready.wait(.1):return True
   if self.p.poll() is not None:return False
  return False
 def finish(self):
  try: rc=self.p.wait(timeout=max(75,args.audio_seconds+20,args.motion_seconds+20))
  except subprocess.TimeoutExpired:
   os.killpg(self.p.pid,signal.SIGTERM);self.p.wait(timeout=10);raise
  self.thread.join();self.end=time.monotonic();return rc
 def stop(self):
  if self.p.poll() is None:
   os.killpg(self.p.pid,signal.SIGTERM);self.p.wait(timeout=10)
def sample():
 v=subprocess.check_output(['nvidia-smi','--query-gpu=memory.used,utilization.gpu','--format=csv,noheader,nounits','-i','0'],text=True,timeout=3).strip().split(',')
 return [time.monotonic(),int(v[0]),int(v[1])]
def phase(name, audio,video):
 samples=[];helper_samples=[];rvc_samples=[];done=threading.Event();runs=[];rr=None
 def monitor():
  while not done.is_set():
   try:
    samples.append(sample())
    if args.dac_decoder:
     paths=list(lock.glob('dac44-child-*.bin'))
     raw=subprocess.check_output(['nvidia-smi','--query-compute-apps=pid,used_memory','--format=csv,noheader,nounits','-i','0'],text=True,timeout=3)
     rows=[(int(k),int(v)) for row in raw.splitlines() for k,v in [row.split(',')]]
     now=time.monotonic_ns()
     if len(paths)==1:
      pid=int(paths[0].name.split('-')[2].split('.')[0])
      used=[v for k,v in rows if k==pid]
      if used:helper_samples.append([now,pid,sum(used)])
     if rr:
      for pid in set(k for k,v in rows):
       try:
        if os.getpgid(pid)==rr.p.pid and (Path('/proc')/str(pid)/'exe').resolve(strict=True)==args.rvc_worker.resolve():
         rvc_samples.append([now,pid,sum(v for k,v in rows if k==pid)])
       except (OSError,ProcessLookupError):pass

   except Exception:pass
   done.wait(.25)
 t=threading.Thread(target=monitor);t.start()
 try:
  time.sleep(.5)
  protected=name=='protected'
  audio_env={**se,'LLL_GPU_AUDIO_PRIORITY':'1','SOUND_EXPECT_AUDIO_PRIORITY':'1'} if protected else se
  video_env={**ve,'LLL_GPU_AUDIO_PRIORITY':'1','SIGHT_SMOKE_EXPECT_AUDIO_WAIT':'1'} if protected else ve
  if name=='adaptive':
   audio_env={**audio_env,'LLL_GPU_ADAPTIVE_CADENCE':'1'}
   video_env={**video_env,'LLL_GPU_ADAPTIVE_CADENCE':'1'}
  ar=vr=rr=None
  if args.motion_seconds:
   vr=Run(name+'-video',sight_cmd,video_env);runs.append(vr)
   if not vr.await_ready(45):raise RuntimeError('Sight never reached motion gate')
   if rvc_cmd:
    rr=Run(name+'-rvc',rvc_cmd,rvc_env);runs.append(rr)
    if not rr.await_ready(30):raise RuntimeError('RVC never reached sustained wet audio')

  if audio:
   ar=Run(name+'-audio',sound_cmd,audio_env);runs.append(ar)
   if not ar.await_ready(40):raise RuntimeError('DAC never reached ready')
  if args.motion_seconds:gate.touch()
  elif video:
   vr=Run(name+'-video',sight_cmd,video_env);runs.append(vr)
  if vr:vrc=vr.finish()
  if ar:arc=ar.finish()
  if rr:rrc=rr.finish()
  assert len(samples)>2
  res={'baseline_mib':samples[0][1],'peak_mib':max(s[1] for s in samples),'samples':len(samples)}
  if ar:
   lines='\n'.join(l for _,l in ar.lines)
   m=re.search(r'DAC_SUSTAINED seconds=(\d+) frames=(\d+) hops=(\d+) sampled_median_ms=([\d.]+) sampled_max_ms=([\d.]+) PASS=(\d+)',lines)
   res['audio']={'exit':arc,'summary':m.groups() if m else None}
   res['audio']['transport_faults']=[dict(zip(('reason','stage','sequence','bytes','errno','elapsed_ms','warm'),f)) for f in re.findall(r'transport reason=(\w+) stage=(\w+) sequence=(\d+) bytes=(\d+) errno=(\d+) elapsed_ms=([\d.]+) warm=(\d+)',lines)]
   res['audio']['pipeline_faults']=[dict(zip(('revision','input_overflow','wet_underrun','wet_overflow','timestamp_gap'),f)) for f in re.findall(r'fault epoch revision=(\d+) input_overflow=(\d+) wet_underrun=(\d+) wet_overflow=(\d+) timestamp_gap=(\d+)',lines)]
   if vr:
    overlap=[l for ts,l in ar.lines if vr.start<=ts<=vr.end and 'DAC_STRESS_SAMPLE' in l]
    res['overlap_audio_samples']=len(overlap)
    res['overlap_ms']=[float(re.search(r'ms=([\d.]+)',l)[1]) for l in overlap]
    # Actual video progress while codec reports completed hops.
    audio_samples=[ts for ts,l in ar.lines if 'DAC_STRESS_SAMPLE' in l]
    res['video_first_matte_during_audio_sampling']=bool(audio_samples) and any(audio_samples[0]-1<=ts<=audio_samples[-1] and 'First real subject matte' in l for ts,l in vr.lines)
  if vr:
   lines='\n'.join(l for _,l in vr.lines)
   res['resident_canvas']=args.resident_canvas
   res['video']={'exit':vrc,'cuda_sessions':lines.count('CUDA session ready'),'warp_counts':re.findall(r'SIGHT_WARP_TELEMETRY gpu=(\d+) cpu=(\d+) denials=(\d+) pass=(\d+)',lines),'inference_avg_ms':re.findall(r'Inference average: ([\d.]+) ms/frame',lines),'multi_pass':'SIGHT_MULTI_FLOW_PASS=1' in lines,'output_pass':'PASS: actual OBS filter changed rendered pixels' in lines,'error':bool(re.search(r'Actual subject mask inference failed|Actual ONNX frame inference failed|Error compiling shader|device_draw \(GL\) failed',lines))}
   res['video']['warp_fallback_reasons']=[int(v) for v in re.findall(r'SIGHT_WARP_FALLBACK generation=\d+ reason=(\d+)',lines)]
   res['video']['resident_counts']=re.findall(r'SIGHT_RESIDENT_CANVAS pairs=(\d+) denials=(\d+) pass=(\d+)',lines)
  audio_ok=not ar or (arc==0 and m is not None and m.group(6)=='1')
  video_ok=not vr or (vrc==0 and res['video']['cuda_sessions']>=4 and len(res['video']['warp_counts'])>=3 and all(int(g)>0 and c=='0' and d=='0' and ok=='1' for g,c,d,ok in res['video']['warp_counts']) and res['video']['multi_pass'] and res['video']['output_pass'] and not res['video']['error'])
  if vr:
   counters=res['video']['resident_counts']
   video_ok=video_ok and len(counters)>=3 and all(d=='0' and ok=='1' and (int(p)>0 if args.resident_canvas=='on' else p=='0') for p,d,ok in counters)
  overlap_ok=not (ar and vr) or (res['overlap_audio_samples']>=5 and res['video_first_matte_during_audio_sampling'])
  if args.motion_seconds or args.cold_trace:
   alines='\n'.join(l for _,l in ar.lines)
   vlines='\n'.join(l for _,l in vr.lines)
   window=re.search(r'DAC_STRESS_TRACE_WINDOW begin=(\d+) end=(\d+)',alines)
   traces=[(int(h),int(ns),float(ms)) for h,ns,ms in re.findall(r'DAC_HOP_TRACE hop=(\d+) finished_ns=(\d+) ms=([\d.]+)',alines)]
   endings=re.findall(r'DAC_HOP_TRACE_END count=(\d+) dropped=(\d+)',alines)
   begin=re.search(r'SIGHT_MOTION_STRESS_BEGIN ns=(\d+) seconds=(\d+)',vlines)
   end=re.search(r'SIGHT_MOTION_STRESS_END ns=(\d+) cycles=(\d+) gpu_a=(\d+) gpu_b=(\d+) pairs_a=(\d+) pairs_b=(\d+) pass=(\d+)',vlines)
   selected=[x for x in traces if window and int(window[1])<x[0]<=int(window[2])]
   trace_ok=bool(window and len(endings)==1 and int(endings[0][0])==len(traces) and endings[0][1]=='0' and
       [x[0] for x in selected]==list(range(int(window[1])+1,int(window[2])+1)) and m and len(selected)==int(m[3]))
   def distribution(rows):
    values=sorted(x[2] for x in rows)
    if not values:return None
    return dict(count=len(values),p50_ms=values[math.ceil(.50*len(values))-1],p95_ms=values[math.ceil(.95*len(values))-1],p99_ms=values[math.ceil(.99*len(values))-1],max_ms=values[-1])
   res['audio']['hop_trace_complete']=trace_ok
   res['audio']['hop_distribution']=distribution(selected)
   audio_ok=audio_ok and trace_ok
   if args.motion_seconds:
    during=[x for x in selected if begin and end and int(begin[1])<=x[1]<=int(end[1])]
    res['audio']['motion_hop_distribution']=distribution(during)
    res['motion']={'begin_ns':int(begin[1]) if begin else None,'end':end.groups() if end else None,
                   'overlap_seconds':(during[-1][1]-during[0][1])/1e9 if len(during)>1 else 0}
    video_ok=video_ok and bool(begin and end and end[7]=='1')
    overlap_ok=bool(begin and end and len(during)>=args.motion_seconds*8 and res['motion']['overlap_seconds']>=args.motion_seconds-2)
   if args.dac_decoder:
    try:
     paths=list(lock.glob('dac44-child-*.bin'))
     for path in paths:shutil.copy2(path,root/path.name)
     if len(paths)!=1 or not paths[0].name.endswith('-'+args.dac_decoder+'.bin'):raise ValueError("actual decoder trace mode mismatch")
     if ('-partial-' in paths[0].name)!=(args.dac_encoder=='partial'):raise ValueError("actual encoder trace mode mismatch")
     if ('-compact-' in paths[0].name)!=(args.dac_arena!='default') or ('-shared-' in paths[0].name)!=(args.dac_arena=='shared'):raise ValueError("actual arena trace mode mismatch")
     data=paths[0].read_bytes()
     reuse=encoder_reused(data)
     paired=join_spans(parent_spans(alines),decode(data))
     if len(paired)!=len(traces):raise ValueError("parent transport trace incomplete")
     motion_rows=[x for x in paired if begin and end and int(begin[1])<=x["finished_ns"]<=int(end[1]) and window and int(window[1])<x["hop"]<=int(window[2])]
     if len(motion_rows)!=len(during):raise ValueError("motion transport coverage mismatch")
     res['decoder']={'mode':args.dac_decoder,'motion_decoder':distribution([(0,0,x['decode_ms']) for x in motion_rows]),'motion_child':distribution([(0,0,x['child_compute_ms']) for x in motion_rows]),'motion_header_wait':distribution([(0,0,x['header_wait_ms']) for x in motion_rows])}
     res['encoder']={'mode':args.dac_encoder,'motion_reuses':sum(x['sequence'] in reuse for x in motion_rows),'motion_encoder':distribution([(0,0,x['encode_ms']) for x in motion_rows])}
     if args.dac_encoder=='partial' and res['encoder']['motion_reuses']<len(motion_rows)*.95:raise ValueError("insufficient actual activation reuse")
     helper_pid=int(paths[0].name.split('-')[2].split('.')[0])
     memory=[x[2] for x in helper_samples if x[1]==helper_pid and begin and end and int(begin[1])<=x[0]<=int(end[1])]
     memory_dist=distribution([(0,0,v) for v in memory])
     res['arena']={'mode':args.dac_arena,'motion_helper_vram_mib':{k.replace('_ms','_mib'):v for k,v in memory_dist.items()} if memory_dist else None}
     if not memory:raise ValueError("no per-helper VRAM measurements during motion")
     (root/'helper-vram.json').write_text(json.dumps(helper_samples,indent=2))
     (root/'decoder-transport.json').write_text(json.dumps(motion_rows,indent=2))
     audio_ok=audio_ok and not res['audio']['transport_faults'] and not res['audio']['pipeline_faults']
    except (ValueError,OSError) as e:
     res['decoder']={'mode':args.dac_decoder,'trace_error':str(e)}
     audio_ok=False
   if args.burst_mode:
    try:
     paths=list(lock.glob('dac44-child-*.bin'))
     for path in paths:shutil.copy2(path,root/path.name)
     if len(paths)!=1:raise ValueError("expected one retired helper trace")
     child=decode(paths[0].read_bytes())
     parent=parent_spans(alines)
     paired=join_spans(parent,child)
     if len(paired)!=len(traces):raise ValueError("parent transport trace incomplete")
     streams={}
     for sid,gen,a,b in re.findall(r'SIGHT_MOTION_TRACE stream=(\d+) generation=(\d+) start_ns=(\d+) end_ns=(\d+)',vlines):
      a,b=int(a),int(b)
      if b<a:raise ValueError("reversed motion interval")
      streams.setdefault(int(sid),[]).append((a,b))
     summaries=re.findall(r'SIGHT_MOTION_TRACE_END stream=(\d+) count=(\d+) dropped=(\d+)',vlines)
     if len(summaries)!=2 or len(streams)!=2 or any(int(d) or len(streams.get(int(sid),[]))!=int(n) for sid,n,d in summaries):
      raise ValueError("missing or dropped motion trace")
     if not begin or not end:raise ValueError("no motion window")
     start,stop=int(begin[1]),int(end[1])
     clipped=[[(max(a,start),min(b,stop)) for a,b in intervals if a<stop and b>start] for intervals in streams.values()]
     overlap=overlap_intervals(*clipped)
     selected_parent=[x for x in paired if start<=x["finished_ns"]<=stop and window and int(window[1])<x["hop"]<=int(window[2])]
     def timing(rows):
      return {k:distribution([(0,0,x[k]) for x in rows]) for k in ("encode_ms","latent_ms","decode_ms","child_compute_ms","request_send_ms","header_wait_ms","reply_pcm_ms","before_child_pcm_ms","decoded_to_parent_header_ms")}
     overlap_hops=[x for x in selected_parent if any(x['request_ns']<b and x['reply_ns']>a for a,b in overlap)]
     failures=[]
     for seq,a,b in re.findall(r'transport reason=\w+ stage=\w+ sequence=(\d+) bytes=\d+ errno=\d+ elapsed_ms=[\d.]+ warm=0 begin_ns=(\d+) end_ns=(\d+)',alines):
      seq,a,b=int(seq),int(a),int(b)
      child_row=child.get(seq)
      observed=[stage for stage,ts in zip(STAGES,child_row or ()) if ts and ts<=b]
      failures.append(dict(sequence=seq,begin_ns=a,end_ns=b,child_checkpoints=child_row,last_child_checkpoint_at_failure=observed[-1] if observed else None,
                           intersects_dual_motion=any(a<y and b>x for x,y in overlap)))
     res["burst"]={"mode":args.burst_mode,"child_requests":len(child),"parent_requests":len(paired),
       "motion_intervals_per_stream":[len(x) for x in clipped],"dual_motion_intervals":len(overlap),
       "dual_motion_ms":sum(b-a for a,b in overlap)/1e6,
       "motion_transport":timing(selected_parent),"dual_motion_transport":timing(overlap_hops),
       "failure_checkpoints":failures}
     (root/'joined-transport.json').write_text(json.dumps(paired,indent=2))
     if len(selected_parent)!=len(during):raise ValueError("motion transport coverage mismatch")
    except (ValueError,OSError) as e:
     res["burst"]={"mode":args.burst_mode,"trace_error":str(e)}
     video_ok=False
   if args.cold_trace:
    phases=[]
    for sid,gen,kind,start,finish,ok in re.findall(r'SIGHT_COLD_PHASE stream=(\d+) generation=(\d+) phase=(\w+) start_ns=(\d+) end_ns=(\d+) ok=(\d+)',vlines):
     start,finish=int(start),int(finish)
     # A hop whose processing interval intersects the phase (not merely
     # whose completion falls in it). The same hop can touch two phases.
     touching=[x for x in selected if x[1]>=start and x[1]-int(x[2]*1e6)<=finish]
     phases.append(dict(stream=int(sid),generation=int(gen),phase=kind,start_ns=start,end_ns=finish,ok=ok=='1',
                        duration_ms=(finish-start)/1e6,hops=distribution(touching)))
    groups={}
    for p in phases:groups.setdefault((p['stream'],p['generation']),[]).append(p)
    complete=[g for g in groups.values() if [p['phase'] for p in g]==['matte_load','flow_load','first_matte','first_flow']]
    # Capture log-receipt timestamp for failed transport as approximate
    # evidence only, separately from exact worker interval timestamps.
    failures=[]
    for ts,line in ar.lines:
     if 'transport reason=' in line:
      ns=int(ts*1e9)
      failures.append(dict(receipt_ns=ns,matching_phases=[dict(stream=p['stream'],phase=p['phase']) for p in phases if p['start_ns']<=ns<=p['end_ns']]))
    res['cold']={'dwell_ms':args.load_dwell_ms,'phases':phases,'failure_receipts':failures,'complete_streams':len(complete)}
    gaps=[(g[2]['start_ns']-g[1]['end_ns'])/1e6 for g in complete]
    res['cold']['load_to_first_matte_ms']=gaps
    video_ok=video_ok and len(complete)==2 and len(phases)==8 and all(p['ok'] and p['end_ns']>=p['start_ns'] for p in phases) and all(g>=args.load_dwell_ms for g in gaps)
    overlap_ok=bool(selected and complete and any(p['hops'] for p in phases if p['phase']=='matte_load'))

  if protected:
   wait_events=[ts for ts,l in vr.lines if 'SIGHT_AUDIO_PRIORITY_WAIT=1 cancelled=1' in l]
   ready_events=[ts for ts,l in vr.lines if 'CUDA session ready' in l]
   audio_end=[ts for ts,l in ar.lines if 'DAC_SUSTAINED' in l]
   res['priority_gate']=bool(wait_events and ready_events and audio_end and wait_events[0]<audio_end[-1]<=ready_events[0] and any('DAC_AUDIO_PRIORITY held=1 PASS=1' in l for _,l in ar.lines) and any('SIGHT_AUDIO_PRIORITY waiting=1 loaded=1 passthrough=1 cancelled=1 PASS=1' in l for _,l in vr.lines))
   overlap_ok=res['priority_gate']
  if rr:
   rlines='\n'.join(l for _,l in rr.lines)
   summary=re.search(r'RVC_STRESS seconds=(\d+) hops=(\d+) retries=(\d+) pass=(\d+)',rlines)
   counts=re.search(r'RVC_PIPELINE_COUNTS input=(\d+) underruns=(\d+) overflow=(\d+) gaps=(\d+) last=(\w+)',rlines)
   sample_rows=re.findall(r'RVC_STRESS_SAMPLE sec=(\d+) status=(\w+) hops=(\d+) ms=([\d.]+) mono=(\d+)',rlines)
   res['rvc']={'exit':rrc,'summary':summary.groups() if summary else None,'pipeline_counts':counts.groups() if counts else None,'sample_count':len(sample_rows)}
   rvc_ok=rrc==0 and bool(summary and int(summary[1])==args.rvc_seconds and summary[3]=='0' and summary[4]=='1' and counts and counts.groups()==('0','0','0','0','none')) and len(sample_rows)==args.rvc_seconds and all(x[1]=='ready' and x[4]=='1' for x in sample_rows)
   try:
    if not summary or not begin or not end or "trace_error" in res.get("decoder",{}):raise ValueError("missing RVC summary, motion window or DAC trace")
    qualified=qualify_rvc(rlines,int(summary[2]),int(begin[1]),int(end[1]),args.motion_seconds)
    rvc_rows=qualified.pop('rows')
    (root/'rvc-motion-hops.json').write_text(json.dumps(rvc_rows,indent=2))
    res['rvc'].update(qualified)
    res['rvc'].update(triple_overlap(vlines,rvc_rows,motion_rows,int(begin[1]),int(end[1])))
    if res['rvc']['rvc_hops_touching_triple']<1:raise ValueError("no observed three-way processing overlap")
    (root/'rvc-helper-vram.json').write_text(json.dumps(rvc_samples,indent=2))
    measured=[x for x in rvc_samples if int(begin[1])<=x[0]<=int(end[1])]
    if len(measured)<args.motion_seconds or len({x[1] for x in measured})!=1:raise ValueError("insufficient or changing RVC helper identity")
    res['rvc']['helper_vram_mib']={k.replace('_ms','_mib'):v for k,v in distribution([(0,0,x[2]) for x in measured]).items()}
   except ValueError as e:
    res['rvc']['trace_error']=str(e);rvc_ok=False
   res['rvc']['pass']=rvc_ok
   overlap_ok=overlap_ok and rvc_ok
  res['pass']=bool(audio_ok and video_ok and overlap_ok)
  print(name,json.dumps(res),flush=True)
  (root/(name+'.json')).write_text(json.dumps({'result':res,'samples':samples},indent=2))
  return res
 except (RuntimeError,ValueError,OSError,subprocess.SubprocessError) as e:
  if args.dac_decoder:
   (root/(name+'-failure.json')).write_text(json.dumps({'decoder':args.dac_decoder,'error':str(e),'samples':samples},indent=2))
  raise
 finally:
  try:
   for r in runs:r.stop()
   if args.dac_decoder:
    for trace in lock.glob('dac44-child-*.bin'):
     shutil.copy2(trace,root/trace.name)
  finally:
   done.set();t.join()
results={}
for name,a,v in [('sound-alone',True,False),('sight-alone',False,True),('mixed',True,True),('protected',True,True),('adaptive',True,True)]:
 if args.phase not in ('all',name):continue
 results[name]=phase(name,a,v)
 time.sleep(1)
(root/'summary.json').write_text(json.dumps(results,indent=2))

raise SystemExit(0 if results and all(r['pass'] for r in results.values()) else 1)
