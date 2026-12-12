"""Opt-in resident Moshi TTS for the private Sound reader. No fallback."""
import hashlib
import io
import os
from pathlib import Path
import select
import socket
import struct
import subprocess
import time
import wave

MAX_WAV=24000*90*2+44
ASSETS={
    'Codes4Fun/tts-1.6b-en_fr-GGUF/config.json':(2420,'sha1','c77faa8902ba9c1ccb47868f7c6a274266322f3f'),
    'Codes4Fun/tts-1.6b-en_fr-GGUF/dsm_tts_1e68beda@240.gguf':(3683732512,'sha256','886f9b4a0effa9b27965e4b8af91bbf6e2019b9a46df92e736ebd1c4c7229ecf'),
    'Codes4Fun/moshi-common/mimi-e351c8d8-125.gguf':(347236032,'sha256','7e0c9ced83cbd035f70b82f1c5602673083fcccec006ea29f48d2e32c60ec697'),
    'Codes4Fun/moshi-common/tokenizer_spm_8k_en_fr.model':(120378,'sha256','cd87dd5d17169151782ac700280ec057e5d658a9afbe238a048ea5ff318cce69'),
    'kyutai/tts-voices/expresso/ex03-ex01_happy_001_channel1_334s.wav.1e68beda@240.safetensors':(256136,'sha256','1ebdba21a44fd08e240da543cde7e551b5a23fdd9bc60fbcb5cc7679b7a4fb33'),
}

def validate(voice,text):
    if voice!='default' or not isinstance(text,str) or not text.strip() or len(text)>600 or any(not 32<=ord(c)<=126 for c in text):
        raise ValueError('Moshi requires its qualified default voice and printable ASCII text (1–600 bytes)')

def check_caller(caller):
    if caller is not None and select.select([caller],[],[],0)[0]:
        raise BrokenPipeError('Speech caller disconnected')

def identity(path):
    s=path.stat()
    return s.st_dev,s.st_ino,s.st_size,s.st_mtime_ns,s.st_ctime_ns

class Worker:
    def __init__(self,worker,runtime,root,quant=None,pair_fd=None):
        self.worker,self.runtime,self.root=(Path(p).resolve(strict=True) for p in (worker,runtime,root))
        self.quant=Path(quant).resolve(strict=True) if quant is not None else None
        self.pair_fd=pair_fd
        if (self.quant is None)!=(pair_fd is None):raise ValueError('Incomplete Moshi pair configuration')
        self.channel=self.child=None
        self.request_cap=16 if self.quant is not None else 4
        self.requests=0
        self.last_use=time.monotonic()
        self.identities=None

    def close(self):
        channel,child=self.channel,self.child
        self.channel=self.child=None
        if channel is not None:channel.close()
        if child is not None:
            if child.poll() is None:
                child.terminate()
                try:child.wait(timeout=1)
                except subprocess.TimeoutExpired:child.kill()
            child.wait()

    def expired(self):
        return self.child is None or self.child.poll() is not None or self.requests>=self.request_cap or time.monotonic()-self.last_use>=20

    def verify_assets(self,caller,deadline):
        identities={}
        for rel,(size,algorithm,digest) in ASSETS.items():
            path=self.root/rel
            before=identity(path)
            if not path.is_file() or before[2]!=size:raise RuntimeError('Unqualified Moshi artifact size')
            h=hashlib.new(algorithm)
            with path.open('rb') as f:
                while block:=f.read(1024*1024):
                    check_caller(caller)
                    if time.monotonic()>=deadline:raise TimeoutError('Moshi asset verification deadline')
                    h.update(block)
            if h.hexdigest()!=digest or before!=identity(path):raise RuntimeError('Unqualified Moshi artifact digest')
            identities[rel]=before
        self.identities=identities

    def receive(self,n,deadline,caller):
        result=bytearray()
        while len(result)<n:
            remaining=deadline-time.monotonic()
            if remaining<=0:raise TimeoutError('Moshi deadline')
            ready,_,_=select.select([self.channel]+([caller] if caller is not None else []),[],[],remaining)
            if caller is not None and caller in ready:raise BrokenPipeError('Speech caller disconnected')
            if self.channel not in ready:raise TimeoutError('Moshi deadline')
            block=self.channel.recv(n-len(result))
            if not block:raise EOFError('Moshi worker closed')
            result.extend(block)
        return bytes(result)

    def packet(self,limit,deadline,caller):
        n,=struct.unpack('<I',self.receive(4,deadline,caller))
        if not 0<n<=limit:raise RuntimeError('Invalid Moshi packet')
        return self.receive(n,deadline,caller)

    def start(self,deadline,caller):
        self.verify_assets(caller,deadline)
        self.channel,peer=socket.socketpair()
        try:
            env=os.environ.copy()
            env.pop('LD_LIBRARY_PATH',None)
            env['SDL_AUDIODRIVER']='dummy'
            extra=[];inherited=(peer.fileno(),)
            if self.quant is not None:
                extra=['--q4-qualification',str(self.quant),'--pair-pressure-fd',str(self.pair_fd),'--pair-extended']
                inherited+=(self.pair_fd,)
            self.child=subprocess.Popen([str(self.worker),str(peer.fileno()),str(self.runtime),str(self.root),*extra],
                pass_fds=inherited,stdin=subprocess.DEVNULL,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,env=env)
        finally:peer.close()
        if self.packet(64,deadline,caller)!=b'READY':raise RuntimeError('Invalid Moshi handshake')
        print('SOUND_MOSHI_READY pid='+str(self.child.pid),flush=True)

    def begin(self,text,deadline,caller,streaming=False):
        if self.child is None:self.start(deadline,caller)
        if self.identities is None or any(identity(self.root/rel)!=v for rel,v in self.identities.items()):
            raise RuntimeError('Moshi model changed')
        check_caller(caller)
        request=text.encode('ascii')
        self.channel.settimeout(max(.001,deadline-time.monotonic()))
        self.channel.sendall(struct.pack('<I',len(request)|(0x80000000 if streaming else 0))+request)
        self.requests+=1
        print('SOUND_MOSHI_REQUEST',self.requests,flush=True)

    def finish(self):
        self.last_use=time.monotonic()
        if self.requests>=self.request_cap:self.close()
        print('SOUND_TTS_PROVIDER model=moshi_native selected=cuda',flush=True)

    def stream(self,voice,text,caller=None):
        validate(voice,text)
        check_caller(caller)
        deadline=time.monotonic()+39
        complete=False
        samples=0
        try:
            self.begin(text,deadline,caller,streaming=True)
            while True:
                n,=struct.unpack('<I',self.receive(4,deadline,caller))
                if n==0:
                    if not samples:raise RuntimeError('Empty Moshi stream')
                    check_caller(caller)
                    complete=True
                    self.finish()
                    return
                if n!=3840 or samples+n//2>24000*40:
                    raise RuntimeError('Invalid Moshi PCM block')
                block=self.receive(n,deadline,caller)
                samples+=n//2
                yield block
        except (BrokenPipeError,GeneratorExit):
            print('SOUND_MOSHI_CANCELLED',flush=True)
            raise
        except (OSError,EOFError,RuntimeError,ValueError) as exc:
            raise RuntimeError('Native Moshi stream failed; no fallback or retry') from exc
        finally:
            if not complete:self.close()

    def synthesize(self,voice,text,caller=None):
        validate(voice,text)
        check_caller(caller)
        deadline=time.monotonic()+39
        try:
            self.begin(text,deadline,caller)
            audio=self.packet(MAX_WAV,deadline,caller)
            with wave.open(io.BytesIO(audio)) as w:
                if (w.getframerate(),w.getnchannels(),w.getsampwidth())!=(24000,1,2) or not 0<w.getnframes()<=24000*90 or len(w.readframes(w.getnframes()))!=w.getnframes()*2:
                    raise RuntimeError('Invalid Moshi WAV')
            check_caller(caller)
        except BrokenPipeError:
            self.close()
            print('SOUND_MOSHI_CANCELLED',flush=True)
            raise
        except (OSError,EOFError,RuntimeError,ValueError,wave.Error) as exc:
            self.close()
            raise RuntimeError('Native Moshi failed; no fallback or retry') from exc
        self.finish()
        return audio
