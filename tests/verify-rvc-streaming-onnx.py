#!/usr/bin/env python3
"""Experimental split RVC ONNX qualification, outside OBS. No model download or fallback."""
import argparse,json,time
from pathlib import Path
import numpy as np

def decode_pitch(salience,threshold=.03):
    bins=np.arange(360,dtype=np.float64)*20+1997.3794084376191
    center=np.argmax(salience,axis=1)
    indices=center[:,None]+np.arange(-4,5)
    valid=(indices>=0)&(indices<360);indices=np.clip(indices,0,359)
    weights=np.take_along_axis(salience,indices,axis=1)*valid
    cents=(weights*bins[indices]).sum(1)/np.maximum(weights.sum(1),1e-12)
    return np.where(salience.max(1)>threshold,10*2**(cents/1200),0).astype(np.float32)

def update_pitch(old,new,hop):
    if not 0<hop<=len(new)<=len(old):raise ValueError('pitch cache geometry')
    out=np.empty_like(old);out[:-len(new)]=old[hop:hop+len(old)-len(new)];out[-len(new):]=new;return out

def decoder_region(context,hop,right,overlap,search,margin):
    start=context-hop-right;n=hop+overlap+search
    if start<0 or start+n>context:raise ValueError('decoder output geometry')
    a=max(0,start-margin);b=min(context,start+n+margin)
    return a,b,start-a,n

def pitch_bins(f0):
    lo=1127*np.log1p(50/700);hi=1127*np.log1p(1100/700)
    mel=1127*np.log1p(f0/700);return np.rint(np.clip(1+(mel-lo)*254/(hi-lo),1,255)).astype(np.int64)

class Stitch:
    def __init__(self,hop,overlap,search):
        self.hop=hop;self.overlap=overlap;self.search=search;self.prev=None;self.fade=(.5-.5*np.cos(np.linspace(0,np.pi,overlap))).astype(np.float32)
    def push(self,x):
        assert len(x)==self.hop+self.overlap+self.search
        offset=0
        if self.prev is not None:
            candidates=np.lib.stride_tricks.sliding_window_view(x[:self.overlap+self.search],self.overlap)
            dot=candidates@self.prev;den=np.sqrt(np.sum(candidates*candidates,axis=1)+1e-10);offset=int(np.argmax(dot/den))
        selected=x[offset:offset+self.hop+self.overlap];out=selected[:self.hop].copy()
        if self.prev is not None:out[:self.overlap]=self.prev*(1-self.fade)+out[:self.overlap]*self.fade
        self.prev=selected[self.hop:].copy();return out

class Engine:
    def __init__(self,root,hop,context,profile=False,reference_cpu=False):
        import onnxruntime as ort
        import librosa
        self.hop=hop;self.context=context;self.root=root;self.profile=profile
        self.meta=json.loads((root/'voice.json').read_text());assert self.meta['version']=='v2' and self.meta['if_f0']==1
        self.rate=self.meta['tgt_sr'];self.zc=self.rate//100;self.channels=self.meta['inter_channels']
        assert self.rate%100==0
        self.audio=np.zeros(context*160,np.float32);self.pitch=np.zeros(context,np.float32);self.initial=True
        self.rng=np.random.default_rng(42);self.mel=librosa.filters.mel(sr=16000,n_fft=1024,n_mels=128,fmin=30,fmax=8000,htk=True).astype(np.float32);self.hann=np.hanning(1025)[:-1].astype(np.float32)
        self.stitch=Stitch(hop*self.zc,3*self.zc,self.zc)
        self.sessions={}
        for name in ('hubert','rmvpe','voice.enc','voice.dec'):
            opt=ort.SessionOptions();opt.intra_op_num_threads=2;opt.log_severity_level=3
            if profile:opt.enable_profiling=True;opt.profile_file_prefix=str(root/(name+'-profile'))
            # ORT may assign shape/control nodes to CPU. Reject session-level fallback;
            # profile identifies actual heavy CPU operators separately.
            providers=['CPUExecutionProvider'] if reference_cpu else [('CUDAExecutionProvider',{'device_id':0,'cudnn_conv_algo_search':'HEURISTIC','arena_extend_strategy':'kSameAsRequested'}),'CPUExecutionProvider']
            s=ort.InferenceSession(str(root/(name+'.onnx')),sess_options=opt,providers=providers);s.disable_fallback()
            expected='CPUExecutionProvider' if reference_cpu else 'CUDAExecutionProvider'
            if s.get_providers()[0]!=expected:raise RuntimeError(f'{name}: {expected} unavailable')
            self.sessions[name]=s
    def pitch_extract(self,audio):
        padded=np.pad(audio,(512,512),mode='reflect');frames=np.lib.stride_tricks.sliding_window_view(padded,1024)[::160]
        mag=np.abs(np.fft.rfft(frames*self.hann,axis=1)).astype(np.float32)
        mel=np.log(np.maximum(self.mel@mag.T,1e-5));n=mel.shape[-1];pad=(-n)%32
        if pad:mel=np.pad(mel,((0,0),(0,pad)),mode='reflect')
        sal=self.sessions['rmvpe'].run(None,{'mel':np.ascontiguousarray(mel[None],dtype=np.float32)})[0][0,:n]
        assert sal.shape==(n,360) and np.isfinite(sal).all();return decode_pitch(sal)[:-1]
    def run(self,chunk,shift=0):
        if len(chunk)!=self.hop*160:raise ValueError('hop size')
        t=time.perf_counter();self.audio[:-len(chunk)]=self.audio[len(chunk):];self.audio[-len(chunk):]=chunk
        # Initial full context; subsequent calls replace recent pitch only.
        n=self.context if self.initial else min(self.context,max(48,self.hop+12))
        p=self.pitch_extract(self.audio[-n*160:]);self.pitch=p if self.initial else update_pitch(self.pitch,p,self.hop);self.initial=False
        f0=self.pitch*2**(shift/12);a=time.perf_counter()
        h=self.sessions['hubert'].run(None,{'input_values':self.audio[None]})[0]
        assert h.shape[0]==1 and h.shape[2]==768 and np.isfinite(h).all()
        feats=np.repeat(np.concatenate((h,h[:,-1:,:]),axis=1),2,axis=1)[:,:self.context];assert feats.shape==(1,self.context,768)
        b=time.perf_counter();sid=np.array([0],np.int64);noise=self.rng.standard_normal((1,self.channels,self.context),dtype=np.float32)
        z=self.sessions['voice.enc'].run(['z'],{'phone':np.ascontiguousarray(feats),'lengths':np.array([self.context],np.int64),'pitch':pitch_bins(f0)[None],'sid':sid,'noise':noise})[0];assert z.shape==(1,self.channels,self.context) and np.isfinite(z).all()
        c=time.perf_counter();start,end,crop,n=decoder_region(self.context,self.hop,6,3,1,8)
        y=self.sessions['voice.dec'].run(None,{'z':np.ascontiguousarray(z[:,:,start:end]),'nsff0':np.ascontiguousarray(f0[None,start:end]),'sid':sid})[0].reshape(-1)
        assert len(y)==(end-start)*self.zc and np.isfinite(y).all(),y.shape
        out=self.stitch.push(y[crop*self.zc:(crop+n)*self.zc]);d=time.perf_counter()
        return out,np.array([a-t,b-a,c-b,d-c,d-t])*1000
    def providers(self):
        heavy={'Conv','ConvTranspose','MatMul','Gemm','GRU','LSTM','Attention','MultiHeadAttention','FusedMatMul','FusedConv','FusedConvTranspose','LayerNormalization','SkipLayerNormalization'}
        result={}
        for name,s in self.sessions.items():
            data=json.loads(Path(s.end_profiling()).read_text());counts={};cpu_heavy=set();gpu_heavy=0
            for e in data:
                args=e.get('args',{});provider=args.get('provider');op=args.get('op_name')
                if provider and op:
                    counts[provider]=counts.get(provider,0)+1
                    if op in heavy:
                        if provider=='CPUExecutionProvider':cpu_heavy.add(op)
                        elif provider=='CUDAExecutionProvider':gpu_heavy+=1
            result[name]={'counts':counts,'cpu_heavy':sorted(cpu_heavy),'cuda_heavy':gpu_heavy}
            if cpu_heavy or gpu_heavy==0:raise RuntimeError(f'{name}: unqualified graph placement {result[name]}')
        return result

def main():
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--models',type=Path,required=True);parser.add_argument('--speech',type=Path,required=True);parser.add_argument('--hop-ms',type=int,choices=(100,150,250),default=150);parser.add_argument('--context-ms',type=int,choices=(1000,1200,2000),default=1200);parser.add_argument('--seconds',type=int,default=20);parser.add_argument('--profile',action='store_true');parser.add_argument('--pace',action='store_true');parser.add_argument('--shift',type=int,default=0);parser.add_argument('--label',default='');args=parser.parse_args()
    if args.label and (not args.label.isascii() or not all(c.isalnum() or c in '-_' for c in args.label)):raise ValueError('invalid label')
    if not 1<=args.seconds<=120:raise ValueError('duration out of range')
    import soundfile as sf
    x,sr=sf.read(str(args.speech),dtype='float32');assert sr==16000 and x.ndim==1 and len(x)>16000 and np.isfinite(x).all()
    engine=Engine(args.models,args.hop_ms//10,args.context_ms//10,args.profile);n=engine.hop*160;warm=max(8,engine.context//engine.hop+2);runs=3 if args.profile else max(1,round(args.seconds*1000/args.hop_ms));samples=[];audio=[];over=0;deadline_misses=0;late=[]
    started=time.perf_counter()
    for i in range(warm+runs):
        # Establish the paced clock after warmup, not before a cold model run.
        if i==warm:started=time.perf_counter();print('RVC_STREAM_READY',flush=True)
        release=started+(i-warm)*args.hop_ms/1000
        if i>=warm and args.pace:time.sleep(max(0,release-time.perf_counter()))
        t0=time.perf_counter();chunk=x[(np.arange(n)+i*n)%len(x)];out,times=engine.run(chunk,args.shift);end=time.perf_counter()
        if i>=warm:
            samples.append(times);audio.append(out);over+=times[-1]>=args.hop_ms
            if args.pace:late.append(max(0,(t0-release)*1000));deadline_misses+=end>release+args.hop_ms/1000
    result=np.concatenate(audio);a=np.array(samples);target=100 if args.hop_ms==150 else args.hop_ms*2/3
    report={'hop_ms':args.hop_ms,'context_ms':args.context_ms,'sample_rate':engine.rate,'hops':runs,'p50_ms':dict(zip(('pitch','hubert','encoder_flow','decoder_stitch','total'),np.percentile(a,50,axis=0).round(3).tolist())),'p95_total_ms':float(np.percentile(a[:,-1],95)),'p99_total_ms':float(np.percentile(a[:,-1],99)),'max_total_ms':float(a[:,-1].max()),'missed_hop_budget':int(over),'target_ms':target,'rms':float(np.sqrt(np.mean(result*result))),'peak':float(np.max(np.abs(result))),'frames':len(result),'finite':bool(np.isfinite(result).all()),'pace':args.pace,'paced_deadline_misses':int(deadline_misses) if args.pace else None,'max_release_late_ms':max(late) if late else None}
    if args.profile:report['providers']=engine.providers()
    ok=report['finite'] and report['rms']>.001 and report['peak']<=1.5 and len(result)==runs*engine.hop*engine.zc and over==0 and deadline_misses==0 and report['p99_total_ms']<=target
    report['pass']=bool(ok);suffix=f'{args.hop_ms}-{args.context_ms}-'+('profile' if args.profile else 'paced' if args.pace else 'throughput')+('-'+args.label if args.label else '');(args.models/('stream-'+suffix+'.json')).write_text(json.dumps(report,indent=2));sf.write(str(args.models/('stream-'+suffix+'.wav')),result,engine.rate,subtype='FLOAT');print(json.dumps(report),flush=True);return 0 if ok else 1
if __name__=='__main__':raise SystemExit(main())
