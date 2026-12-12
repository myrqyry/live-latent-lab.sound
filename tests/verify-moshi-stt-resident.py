"""Real native STT qualification, no microphone or OBS. Local pinned assets only."""
import hashlib,os,pathlib,socket,struct,subprocess,sys,tempfile,time,wave
import fcntl
base=pathlib.Path(sys.argv[1]);worker=pathlib.Path(sys.argv[2]);runtime=base/'moshi-bin-linux-x64-v0.8.0-beta'
fixtures=pathlib.Path(sys.argv[3]) if len(sys.argv)>3 else base/'reset-final.ZYRUqA'
# Verify exactly the four pinned artifacts before the actual inference run.
for rel,algorithm,digest in [
    ('Codes4Fun/stt-1b-en_fr-GGUF/config.json','sha1','727cbbd1e81d85701cb3bb8287d52a654cd58ac1'),
    ('Codes4Fun/stt-1b-en_fr-GGUF/model.gguf','sha256','0f41ae65389fbb6cc6179a742e5332f586026d4f4c1a503336eafba3b992ba04'),
    ('Codes4Fun/moshi-common/mimi-e351c8d8-125.gguf','sha256','7e0c9ced83cbd035f70b82f1c5602673083fcccec006ea29f48d2e32c60ec697'),
    ('Codes4Fun/moshi-common/tokenizer_spm_8k_en_fr.model','sha256','cd87dd5d17169151782ac700280ec057e5d658a9afbe238a048ea5ff318cce69'),
]:
    with (base/'models'/rel).open('rb') as f:
        assert hashlib.file_digest(f,algorithm).hexdigest()==digest,rel
print('MOSHI_STT_ASSETS_PASS=1',flush=True)
def refuse(root,env,expected):
    a,b=socket.socketpair()
    try:
        result=subprocess.run([str(worker),str(b.fileno()),str(runtime),str(root)],pass_fds=(b.fileno(),),env=env,capture_output=True,timeout=10)
        assert result.returncode==1 and expected in result.stderr,result.stderr
    finally:a.close();b.close()
with tempfile.TemporaryDirectory(prefix='moshi-stt-admission-') as tmp:
    env=dict(os.environ,LLL_GPU_INIT_LOCK_DIR=tmp)
    refuse(tmp,env,b'missing STT artifact')
    for lock,error in [('lll-gpu-init-v1.lock',b'GPU initialization busy'),('lll-gpu-audio-pressure-v1.lock',b'GPU audio pressure busy')]:
        with open(pathlib.Path(tmp)/lock,'w') as f:
            os.fchmod(f.fileno(),0o600);fcntl.flock(f,fcntl.LOCK_EX|fcntl.LOCK_NB)
            refuse(base/'models',env,error)
print('MOSHI_STT_ADMISSION_PASS=1',flush=True)
with tempfile.TemporaryDirectory(prefix='moshi-stt-bad-asset-') as tmp:
    root=pathlib.Path(tmp)
    model=root/'Codes4Fun/stt-1b-en_fr-GGUF';model.mkdir(parents=True)
    (root/'Codes4Fun/moshi-common').symlink_to(base/'models/Codes4Fun/moshi-common')
    (model/'model.gguf').symlink_to(base/'models/Codes4Fun/stt-1b-en_fr-GGUF/model.gguf')
    cfg=(base/'models/Codes4Fun/stt-1b-en_fr-GGUF/config.json').read_bytes()
    (model/'config.json').write_bytes(b' '+cfg[1:])
    # Dedicated same-user admission fixture; failure precedes GPU load.
    refuse(root,dict(os.environ,LLL_GPU_INIT_LOCK_DIR=tmp),b'unqualified STT artifact')
print('MOSHI_STT_CORRUPT_ASSET_PASS=1',flush=True)
parent,child=socket.socketpair();parent.settimeout(40)
try:proc=subprocess.Popen([str(worker),str(child.fileno()),str(runtime),str(base/'models')],pass_fds=(child.fileno(),),stdin=subprocess.DEVNULL)
finally:child.close()
def exact(n):
    data=bytearray()
    while len(data)<n:
        block=parent.recv(n-len(data));assert block,'worker closed';data.extend(block)
    return bytes(data)
def packet():
    n,=struct.unpack('<I',exact(4));assert n<=8192;return exact(n)
def exchange(data):
    parent.sendall(struct.pack('<I',len(data))+data);return packet().decode('utf-8')
try:
    assert packet()==b'READY'
    results=[]
    for i in (1,2,1):
        with wave.open(str(fixtures/f'resident-{i}.wav')) as w:
            assert (w.getframerate(),w.getnchannels(),w.getsampwidth())==(24000,1,2)
            data=w.readframes(w.getnframes())
        assert exchange(b'R')==''
        t=time.monotonic();partials=[]
        for offset in range(0,len(data),3840):
            partial=exchange(data[offset:offset+3840].ljust(3840,b'\0'))
            if partial and (not partials or partials[-1]!=partial):partials.append(partial)
        result=exchange(b'');elapsed=time.monotonic()-t
        assert partials and result.strip(),(partials,result)
        assert result.startswith(partials[-1]),(partials,result)
        assert proc.poll() is None
        results.append(result)
        print(f'MOSHI_STT pid={proc.pid} audio={len(data)/48000:.2f} wall={elapsed:.3f} partials={len(partials)} text={result!r}',flush=True)
    assert results[0]==results[2]!=results[1],results
    assert 'brown fox' in results[0].lower() and 'lazy dog' in results[0].lower(),results
    assert 'hello' in results[1].lower(),results
    # Discard a partly recognized phrase; reset must erase it rather than publish it.
    assert exchange(b'R')==''
    with wave.open(str(fixtures/'resident-1.wav')) as w:data=w.readframes(w.getnframes())
    partial=''
    for offset in range(0,len(data)//2,3840):partial=exchange(data[offset:offset+3840].ljust(3840,b'\0'))
    assert partial.strip()
    assert exchange(b'R')==''
    with wave.open(str(fixtures/'resident-2.wav')) as w:data=w.readframes(w.getnframes())
    for offset in range(0,len(data),3840):exchange(data[offset:offset+3840].ljust(3840,b'\0'))
    assert exchange(b'')==results[1]
    assert exchange(b'R')==''
    parent.sendall(struct.pack('<I',2)+b'xx');assert proc.wait(timeout=10)==1
    print('MOSHI_STT_DISCARD_PASS=1',flush=True)
    print('MOSHI_STT_RESIDENT_PASS=1',flush=True)
finally:
    parent.close()
    if proc.poll() is None:
        proc.terminate()
        try:proc.wait(timeout=2)
        except subprocess.TimeoutExpired:proc.kill();proc.wait()
