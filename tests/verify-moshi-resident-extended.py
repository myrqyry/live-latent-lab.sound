"""Actual pinned paired Q4 TTS: 16 requests, alternating WAV and streaming.
Arguments: WORKER RELEASE MODELS DERIVED_Q4 EXISTING_EMPTY_OUTPUT_DIR.
Uses the real exclusive pressure lease, no external workloads altered.
"""
import fcntl,hashlib,io,os,pathlib,socket,stat,struct,subprocess as sp,sys,time,wave
binary,runtime,models,quant,out=map(lambda p:pathlib.Path(p).resolve(),sys.argv[1:])
assert out.is_dir() and not any(out.iterdir())
root=os.environ.get('LLL_GPU_INIT_LOCK_DIR') or os.environ.get('XDG_RUNTIME_DIR') or f'/run/user/{os.geteuid()}'
d=os.open(root,os.O_RDONLY|os.O_DIRECTORY|os.O_NOFOLLOW|os.O_CLOEXEC)
lease=None;proc=None;a=None
try:
    s=os.fstat(d);assert s.st_uid==os.geteuid() and not s.st_mode&0o77
    lease=os.open('lll-gpu-audio-pressure-v1.lock',os.O_CREAT|os.O_RDWR|os.O_NOFOLLOW|os.O_NONBLOCK|os.O_CLOEXEC,0o600,dir_fd=d)
    s=os.fstat(lease);assert stat.S_ISREG(s.st_mode) and s.st_uid==os.geteuid() and s.st_nlink==1 and not s.st_mode&0o77
    fcntl.flock(lease,fcntl.LOCK_EX|fcntl.LOCK_NB)
    free=int(sp.check_output(['nvidia-smi','--query-gpu=memory.free','--format=csv,noheader,nounits'],text=True).strip())
    assert free>=4500,free
    a,b=socket.socketpair();a.settimeout(40)
    try:
        with (out/'native.log').open('w') as log:
            proc=sp.Popen([str(binary),str(b.fileno()),str(runtime),str(models),'--q4-qualification',str(quant),'--pair-pressure-fd',str(lease),'--pair-extended'],pass_fds=(b.fileno(),lease),stdin=sp.DEVNULL,stdout=log,stderr=log)
    finally:b.close()
    def exact(n):
        data=bytearray()
        while len(data)<n:
            x=a.recv(n-len(data))
            if not x:raise EOFError('native worker retired early')
            data.extend(x)
        return bytes(data)
    def packet(limit):
        n,=struct.unpack('<I',exact(4));assert n<=limit
        return exact(n)
    def memory():
        rss=int(next(l.split()[1] for l in pathlib.Path(f'/proc/{proc.pid}/status').read_text().splitlines() if l.startswith('VmRSS:')))
        rows=sp.check_output(['nvidia-smi','--query-compute-apps=pid,used_gpu_memory','--format=csv,noheader,nounits'],text=True)
        gpu={int(x.split(',')[0]):int(x.split(',')[1]) for x in rows.splitlines() if ',' in x}
        return rss,gpu.get(proc.pid,0)
    assert packet(64)==b'READY'
    known={};samples=[]
    for i in range(16):
        phrase=[b'Hello from Live Latent Lab.',b'The quick brown fox jumps over the lazy dog.'][i%2]
        streaming=(i//2)%2==1
        start=time.monotonic();a.sendall(struct.pack('<I',len(phrase)|(0x80000000 if streaming else 0))+phrase)
        if streaming:
            blocks=[]
            while True:
                x=packet(3840)
                if not x:break
                assert len(x)==3840 and len(blocks)<500
                blocks.append(x)
            pcm=b''.join(blocks)
        else:
            with wave.open(io.BytesIO(packet(4320044))) as w:
                assert (w.getframerate(),w.getnchannels(),w.getsampwidth())==(24000,1,2)
                pcm=w.readframes(w.getnframes())
        assert len(pcm)>48000 and any(pcm)
        digest=hashlib.sha256(pcm).hexdigest()
        assert known.setdefault(phrase,digest)==digest,(i,digest)
        assert len(set(known.values()))==len(known)
        if i<15:
            assert proc.poll() is None
            rss,gpu=memory();samples.append((rss,gpu))
        else:rss,gpu=0,0
        print(f'MOSHI_EXTENDED round={i+1} pid={proc.pid} streaming={int(streaming)} seconds={time.monotonic()-start:.3f} audio={len(pcm)/48000:.3f} rss_kib={rss} gpu_mib={gpu} sha256={digest}',flush=True)
    assert proc.wait(timeout=5)==0
    assert max(g for _,g in samples)-min(g for _,g in samples)<=128,samples
    # Allow initial allocator warmup, reject large continuing RSS growth.
    assert max(r for r,_ in samples[3:])-min(r for r,_ in samples[3:])<=128*1024,samples
    print('MOSHI_EXTENDED_PASS=1',flush=True)
finally:
    if a is not None:a.close()
    if proc is not None and proc.poll() is None:
        proc.terminate()
        try:proc.wait(timeout=2)
        except sp.TimeoutExpired:proc.kill();proc.wait()
    if lease is not None:os.close(lease)
    os.close(d)
