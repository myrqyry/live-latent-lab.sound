"""Measure actual separate CUDA residency and verify exclusive admission.
Arguments: STT executable, TTS executable, release dir, models, 24k WAV, empty evidence dir, [derived STT GGUF [derived TTS GGUF]].
No lock override, no production OBS, no microphone.
"""
import subprocess as sp, socket, struct, pathlib, sys, time, threading, wave, csv, io
stt,tts,runtime,root,fixture,out=map(pathlib.Path,sys.argv[1:7])
quant_args=["--q4-qualification",str(pathlib.Path(sys.argv[7]).resolve())] if len(sys.argv)>7 else []
tts_quant_args=["--q4-qualification",str(pathlib.Path(sys.argv[8]).resolve())] if len(sys.argv)>8 else []
assert out.is_dir() and not any(out.iterdir()),'Use a new empty evidence directory'
def gpu():
    return int(sp.check_output(['nvidia-smi','--query-gpu=memory.free','--format=csv,noheader,nounits'],text=True).strip().splitlines()[0])
def used(pid):
    for line in sp.check_output(['nvidia-smi','--query-compute-apps=pid,used_gpu_memory','--format=csv,noheader,nounits'],text=True).splitlines():
        fields=line.split(',')
        if len(fields)==2 and fields[0].strip()==str(pid):return int(fields[1].strip())
    return 0
def exact(s,n):
    b=bytearray()
    while len(b)<n:
        x=s.recv(n-len(b))
        if not x:raise EOFError()
        b.extend(x)
    return bytes(b)
def packet(s):
    n,=struct.unpack('<I',exact(s,4));assert n<=4320044;return exact(s,n)
def exchange(s,b):
    s.sendall(struct.pack('<I',len(b))+b);return packet(s)
for name,exe in [('stt',stt),('tts',tts)]:
    before=gpu();p,c=socket.socketpair();p.settimeout(45)
    with (out/(name+'.log')).open('w') as log:
        child=sp.Popen([str(exe),str(c.fileno()),str(runtime),str(root),*(quant_args if name=="stt" else tts_quant_args)],pass_fds=(c.fileno(),),stdin=sp.DEVNULL,stdout=log,stderr=log)
    c.close()
    stop=threading.Event();samples=[]
    def sample():
        while not stop.is_set():
            try:samples.append((time.monotonic(),gpu(),used(child.pid)))
            except (ValueError,sp.CalledProcessError):pass
            stop.wait(.10)
    th=threading.Thread(target=sample);th.start()
    try:
        t=time.monotonic();assert packet(p)==b'READY';startup=time.monotonic()-t
        resident=used(child.pid);free_ready=gpu()
        if name=='stt':
            assert exchange(p,b'R')==b''
            with wave.open(str(fixture)) as w:data=w.readframes(w.getnframes())
            for offset in range(0,len(data),3840):exchange(p,data[offset:offset+3840].ljust(3840,b'\0'))
            result=exchange(p,b'').decode();assert 'brown fox' in result and 'lazy dog' in result
            # Verify a second real native worker refuses the existing pressure lease before allocating models.
            a,b=socket.socketpair()
            try:
                rejected=sp.run([str(tts),str(b.fileno()),str(runtime),str(root)],pass_fds=(b.fileno(),),capture_output=True,timeout=10)
                assert rejected.returncode==1 and b'GPU audio pressure' in rejected.stderr,rejected.stderr[-500:]
                print('COEXISTENCE_REFUSAL_PASS=1',flush=True)
            finally:a.close();b.close()
        else:
            result=exchange(p,b'The quick brown fox jumps over the lazy dog.')
            with wave.open(io.BytesIO(result)) as w:assert w.getnframes()>24000 and any(w.readframes(w.getnframes()))
        time.sleep(.3)
    finally:
        p.close()
        try:child.wait(timeout=3)
        except sp.TimeoutExpired:
            child.terminate()
            try:child.wait(timeout=2)
            except sp.TimeoutExpired:child.kill();child.wait()
        stop.set();th.join()
    assert samples
    with (out/(name+'.csv')).open('w') as f:
        w=csv.writer(f);w.writerow(['monotonic','gpu_free_mib','worker_mib']);w.writerows(samples)
    print(f'{name}: baseline_free={before} ready_free={free_ready} ready_worker={resident} peak_worker={max(s[2] for s in samples)} min_free={min(s[1] for s in samples)} load_s={startup:.3f} after_free={gpu()}',flush=True)
print('SEQUENTIAL_HANDOFF_PASS=1',flush=True)
