"""Standalone supervised CUDA pair qualification, not an OBS provider.
STT TTS RELEASE MODELS WAV STT_Q4 TTS_Q4 NEW_EMPTY_EVIDENCE_DIR
Own one canonical pressure lease for exactly these two children.
"""
import concurrent.futures as cf
import csv,fcntl,io,os,pathlib,socket,stat,struct,subprocess as sp,sys,threading,time,wave
stt,tts,runtime,models,fixture,stt_q4,tts_q4,out=map(lambda p:pathlib.Path(p).resolve(),sys.argv[1:])
assert out.is_dir() and not any(out.iterdir())
def gpu():
    rows=sp.check_output(['nvidia-smi','--query-gpu=memory.free','--format=csv,noheader,nounits'],text=True,timeout=3).splitlines()
    assert len(rows)==1,'single NVIDIA GPU qualification only'
    return int(rows[0])
def usage():
    rows=sp.check_output(['nvidia-smi','--query-compute-apps=pid,used_gpu_memory','--format=csv,noheader,nounits'],text=True,timeout=3).splitlines()
    return {int(r.split(',')[0]):int(r.split(',')[1]) for r in rows if ',' in r}
def pressure_fd():
    root=os.environ.get('LLL_GPU_INIT_LOCK_DIR') or os.environ.get('XDG_RUNTIME_DIR') or f'/run/user/{os.geteuid()}'
    assert os.path.isabs(root)
    d=os.open(root,os.O_RDONLY|os.O_DIRECTORY|os.O_NOFOLLOW|os.O_CLOEXEC)
    try:
        s=os.fstat(d);assert s.st_uid==os.geteuid() and not s.st_mode&0o77
        fd=os.open('lll-gpu-audio-pressure-v1.lock',os.O_CREAT|os.O_RDWR|os.O_NOFOLLOW|os.O_CLOEXEC|os.O_NONBLOCK,0o600,dir_fd=d)
        try:
            s=os.fstat(fd)
            assert stat.S_ISREG(s.st_mode) and s.st_uid==os.geteuid() and s.st_nlink==1 and not s.st_mode&0o77
            fcntl.flock(fd,fcntl.LOCK_EX|fcntl.LOCK_NB)
            return fd
        except BaseException:os.close(fd);raise
    finally:os.close(d)
class Worker:
    def __init__(self,exe,quant,lease,name):
        self.sock,c=socket.socketpair();self.sock.settimeout(35)
        try:
            with (out/(name+'.log')).open('w') as log:
                self.proc=sp.Popen([str(exe),str(c.fileno()),str(runtime),str(models),'--q4-qualification',str(quant),'--pair-pressure-fd',str(lease)],pass_fds=(c.fileno(),lease),stdin=sp.DEVNULL,stdout=log,stderr=log)
        except BaseException:self.sock.close();raise
        finally:c.close()
    def exact(self,n):
        data=bytearray()
        while len(data)<n:
            b=self.sock.recv(n-len(data))
            if not b:raise EOFError('child closed')
            data.extend(b)
        return bytes(data)
    def packet(self,limit=4320044):
        n,=struct.unpack('<I',self.exact(4));assert n<=limit
        return self.exact(n)
    def exchange(self,data):
        self.sock.sendall(struct.pack('<I',len(data))+data)
        return self.packet()
    def close(self):
        self.sock.close()
        try:self.proc.wait(timeout=3)
        except sp.TimeoutExpired:
            self.proc.terminate()
            try:self.proc.wait(timeout=2)
            except sp.TimeoutExpired:self.proc.kill();self.proc.wait()
with wave.open(str(fixture)) as w:
    assert (w.getframerate(),w.getnchannels(),w.getsampwidth())==(24000,1,2)
    data=w.readframes(w.getnframes())
def recognize(worker):
    assert worker.exchange(b'R')==b''
    start=time.monotonic();partials=0;previous=b'';first=None
    # Feed at real audio cadence; a slow exchange cannot be hidden by sleeping.
    for i,offset in enumerate(range(0,len(data),3840)):
        time.sleep(max(0,start+i*.08-time.monotonic()))
        result=worker.exchange(data[offset:offset+3840].ljust(3840,b'\0'))
        if result and result!=previous:
            partials+=1;previous=result
            if first is None:first=time.monotonic()-start
    final=worker.exchange(b'').decode()
    elapsed=time.monotonic()-start
    assert 'brown fox' in final.lower() and 'lazy dog' in final.lower(),final
    assert partials>=2
    return elapsed,partials,first,final
def speak(worker,phrase):
    start=time.monotonic()
    worker.sock.sendall(struct.pack('<I',len(phrase)|0x80000000)+phrase)
    blocks=[];first=None
    while True:
        block=worker.packet(3840)
        if not block:break
        assert len(block)==3840 and len(blocks)<500
        if first is None:first=time.monotonic()-start
        blocks.append(block)
    audio=b''.join(blocks)
    assert len(audio)>48000 and any(audio)
    return time.monotonic()-start,first,audio
lease=pressure_fd();children=[];stop=threading.Event();samples=[];fault=[]
baseline=0
def sample():
    while not stop.is_set():
        try:
            free=gpu();u=usage()
            samples.append((time.monotonic(),free,*(u.get(c.proc.pid,0) for c in children)))
            if free<768:
                fault.append(f'GPU reserve dropped to {free} MiB')
                for c in children:
                    if c.proc.poll() is None:c.proc.terminate()
                return
        except Exception as e:
            fault.append(f'monitor failed: {e}')
            for c in children:
                if c.proc.poll() is None:c.proc.terminate()
            return
        stop.wait(.20)
monitor=threading.Thread(target=sample)
try:
    baseline=gpu()
    assert baseline>=5500,f'initial free VRAM {baseline} below 5500 MiB'
    monitor.start()
    speaker=Worker(tts,tts_q4,lease,'tts');children.append(speaker)
    assert speaker.packet(64)==b'READY' and not fault
    first_free=gpu()
    assert first_free>=2300
    listener=Worker(stt,stt_q4,lease,'stt');children.append(listener)
    assert listener.packet(64)==b'READY' and not fault
    u=usage();assert all(u.get(c.proc.pid,0)>0 for c in children)
    print(f'PAIR_RESIDENT baseline={baseline} after_tts={first_free} after_both={gpu()} tts_pid={speaker.proc.pid} stt_pid={listener.proc.pid}',flush=True)
    # Dropping the supervisor's copy must not release admission while either child lives.
    os.close(lease);lease=None
    try:unexpected=pressure_fd()
    except BlockingIOError:pass
    else:os.close(unexpected);raise AssertionError('pressure lease escaped')
    # Both actual independent provider and canonical observer must remain blocked.
    a,b=socket.socketpair()
    try:
        r=sp.run([str(stt),str(b.fileno()),str(runtime),str(models)],pass_fds=(b.fileno(),),capture_output=True,timeout=10)
        assert r.returncode==1 and b'GPU audio pressure' in r.stderr,r.stderr
    finally:a.close();b.close()
    print('PAIR_EXTERNAL_REFUSAL_PASS=1',flush=True)
    results=[]
    for i,phrase in enumerate([b'The quick brown fox jumps over the lazy dog.',b'Hello from Live Latent Lab.',b'The quick brown fox jumps over the lazy dog.']):
        with cf.ThreadPoolExecutor(max_workers=2) as pool:
            t=pool.submit(speak,speaker,phrase);r=pool.submit(recognize,listener)
            tw,tf,pcm=t.result(timeout=40);rw,rp,rf,text=r.result(timeout=40)
        assert not fault and all(c.proc.poll() is None for c in children)
        results.append(pcm)
        with wave.open(str(out/f'resident-{i+1}.wav'),'wb') as w:
            w.setparams((1,2,24000,0,'NONE','not compressed'));w.writeframes(pcm)
        print(f'PAIR_INFERENCE round={i+1} tts_wall={tw:.3f} tts_first={tf:.3f} tts_audio={len(pcm)/48000:.3f} stt_wall={rw:.3f} stt_first={rf:.3f} partials={rp} transcript={text!r}',flush=True)
    assert results[0]==results[2]!=results[1]
    # Cancel an audible fourth synthesis; the surviving listener must
    # still recognize and retain the exclusive reservation.
    phrase=b'This longer utterance verifies that cancellation does not interrupt the separate speech recognizer.'
    speaker.sock.sendall(struct.pack('<I',len(phrase)|0x80000000)+phrase)
    assert len(speaker.packet(3840))==3840
    speaker.close()
    try:unexpected=pressure_fd()
    except BlockingIOError:pass
    else:os.close(unexpected);raise AssertionError('listener lost pressure lease')
    rw,rp,rf,text=recognize(listener)
    assert listener.proc.poll() is None and not fault
    print(f'PAIR_CANCEL_RECOVERY_PASS=1 stt_wall={rw:.3f} partials={rp} transcript={text!r}',flush=True)
    listener.close()
    test=pressure_fd();os.close(test)
    print('PAIR_RELEASE_PASS=1',flush=True)
finally:
    stop.set()
    if monitor.ident is not None:monitor.join()
    for c in reversed(children):c.close()
    if lease is not None:os.close(lease)
    with (out/'memory.csv').open('w') as f:
        w=csv.writer(f);w.writerow(['monotonic','free_mib','tts_mib','stt_mib'])
        for row in samples:w.writerow(list(row)+[0]*(4-len(row)))
    print(f'PAIR_MEMORY min_free={min((s[1] for s in samples),default=baseline)} peak_sum={max((sum(s[2:]) for s in samples),default=0)} after_free={gpu()} faults={fault}',flush=True)
assert not fault
print('MOSHI_CUDA_PAIR_PASS=1',flush=True)
