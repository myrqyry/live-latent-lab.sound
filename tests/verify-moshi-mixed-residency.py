"""Explicit CPU STT/CUDA TTS experiment on the qualified Linux runtime.
Arguments: STT executable, TTS executable, release dir, models, 24k WAV, [4|8] threads, [derived STT GGUF].
No production OBS, microphone, network or GPU lock override.
"""
import concurrent.futures,io,pathlib,socket,struct,subprocess,time,wave,sys
stt,tts,runtime,root,fixture=map(pathlib.Path,sys.argv[1:6])
threads=sys.argv[6] if len(sys.argv)>6 else "4"
quant_args=["--q4-qualification",str(pathlib.Path(sys.argv[7]).resolve())] if len(sys.argv)>7 else []
assert threads in ("4","8")
def gpu_free():
    return int(subprocess.check_output(['nvidia-smi','--query-gpu=memory.free','--format=csv,noheader,nounits'],text=True).strip().splitlines()[0])
def gpu_pid(pid):
    rows=subprocess.check_output(['nvidia-smi','--query-compute-apps=pid,used_gpu_memory','--format=csv,noheader,nounits'],text=True).splitlines()
    return next((int(r.split(',')[1]) for r in rows if r.split(',')[0].strip()==str(pid)),0)
class Worker:
    def __init__(self,exe,*extra):
        self.sock,child=socket.socketpair();self.sock.settimeout(60)
        try:self.proc=subprocess.Popen([str(exe),str(child.fileno()),str(runtime),str(root),*extra],pass_fds=(child.fileno(),),stdin=subprocess.DEVNULL)
        finally:child.close()
    def __enter__(self):
        try:assert self.packet()==b'READY'
        except BaseException:self.__exit__(None,None,None);raise
        return self
    def __exit__(self,*_):
        self.sock.close()
        try:self.proc.wait(timeout=3)
        except subprocess.TimeoutExpired:
            self.proc.terminate()
            try:self.proc.wait(timeout=2)
            except subprocess.TimeoutExpired:self.proc.kill();self.proc.wait()
    def exact(self,n):
        b=bytearray()
        while len(b)<n:
            x=self.sock.recv(n-len(b))
            if not x:raise EOFError('worker disconnected')
            b.extend(x)
        return bytes(b)
    def packet(self):
        n,=struct.unpack('<I',self.exact(4));assert n<=4320044;return self.exact(n)
    def exchange(self,b):
        self.sock.sendall(struct.pack('<I',len(b))+b);return self.packet()
with wave.open(str(fixture)) as w:
    assert (w.getframerate(),w.getnchannels(),w.getsampwidth())==(24000,1,2)
    data=w.readframes(w.getnframes())
def recognize(worker):
    assert worker.exchange(b'R')==b''
    start=time.monotonic();partials=0;previous=b''
    for offset in range(0,len(data),3840):
        result=worker.exchange(data[offset:offset+3840].ljust(3840,b'\0'))
        if result and result!=previous:partials+=1;previous=result
    final=worker.exchange(b'').decode()
    elapsed=time.monotonic()-start
    assert 'brown fox' in final.lower() and 'lazy dog' in final.lower(),final
    assert partials>=2 and gpu_pid(worker.proc.pid)==0
    return elapsed,partials,final
baseline=gpu_free()
with Worker(tts) as speaker:
    tts_ready=gpu_free()
    with Worker(stt,*quant_args,'--cpu-qualification',threads) as listener:
        assert gpu_pid(listener.proc.pid)==0 and gpu_pid(speaker.proc.pid)>0
        print(f'MIXED_RESIDENT gpu_free_before={baseline} gpu_free_tts={tts_ready} gpu_free_both={gpu_free()} tts_pid={speaker.proc.pid} stt_pid={listener.proc.pid}',flush=True)
        with concurrent.futures.ThreadPoolExecutor(max_workers=1) as pool:
            def synthesize():
                start=time.monotonic()
                pcm=speaker.exchange(b'The quick brown fox jumps over the lazy dog.')
                return pcm,time.monotonic()-start
            pending=pool.submit(synthesize)
            start=time.monotonic()
            elapsed,partials,final=recognize(listener)
            overlap=not pending.done()
            pcm,tts_wall=pending.result(timeout=40)
            wall=time.monotonic()-start
        with wave.open(io.BytesIO(pcm)) as w:
            seconds=w.getnframes()/w.getframerate()
            assert seconds>1 and any(w.readframes(w.getnframes()))
        assert speaker.proc.poll() is None and listener.proc.poll() is None
        print(f'MIXED_INFERENCE q4={int(bool(quant_args))} threads={threads} tts_wall={tts_wall:.3f} stt_wall={elapsed:.3f} stt_audio={len(data)/48000:.3f} partials={partials} tts_audio={seconds:.3f} combined_wall={wall:.3f} tts_pending_at_stt_end={int(overlap)} text={final!r}',flush=True)
        assert gpu_pid(listener.proc.pid)==0
print('MIXED_RESIDENCY_PASS=1 after_free='+str(gpu_free()),flush=True)
