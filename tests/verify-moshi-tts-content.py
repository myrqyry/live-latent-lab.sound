"""Check two generated WAVs with independent original BF16 CPU STT.
This is a limited content check, not a listening or broad ASR quality benchmark.
Arguments: STT executable, release dir, model root, directory of resident-1/2.wav.
"""
import pathlib,socket,struct,subprocess,sys,wave,time
stt,runtime,models,fixtures=map(pathlib.Path,sys.argv[1:5])
a,b=socket.socketpair();a.settimeout(45)
try:
    proc=subprocess.Popen([str(stt),str(b.fileno()),str(runtime),str(models),'--cpu-qualification','4'],pass_fds=(b.fileno(),),stdin=subprocess.DEVNULL)
finally:b.close()
def exact(n):
    data=bytearray()
    while len(data)<n:
        block=a.recv(n-len(data))
        if not block:raise EOFError('STT worker closed')
        data.extend(block)
    return bytes(data)
def packet():
    n,=struct.unpack('<I',exact(4));assert n<=8192;return exact(n)
def exchange(data):
    a.sendall(struct.pack('<I',len(data))+data)
    return packet().decode('utf-8')
try:
    assert packet()==b'READY'
    results=[]
    for i in (1,2):
        with wave.open(str(fixtures/f'resident-{i}.wav')) as w:
            assert (w.getframerate(),w.getnchannels(),w.getsampwidth())==(24000,1,2)
            data=w.readframes(w.getnframes())
        assert exchange(b'R')==''
        start=time.monotonic()
        for offset in range(0,len(data),3840):
            exchange(data[offset:offset+3840].ljust(3840,b'\0'))
        result=exchange(b'').lower()
        results.append(result)
        print(f'MOSHI_TTS_CONTENT phrase={i} wall={time.monotonic()-start:.3f} text={result!r}',flush=True)
    assert 'brown fox' in results[0] and 'lazy dog' in results[0],results
    assert 'hello' in results[1] and 'lab' in results[1],results
    print('MOSHI_TTS_CONTENT_PASS=1',flush=True)
finally:
    a.close()
    try:proc.wait(timeout=3)
    except subprocess.TimeoutExpired:
        proc.terminate()
        try:proc.wait(timeout=2)
        except subprocess.TimeoutExpired:proc.kill();proc.wait()
