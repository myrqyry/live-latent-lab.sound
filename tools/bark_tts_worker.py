#!/usr/bin/env python3
"""Private local Bark endpoint; one bounded, idle-evicted resident native child."""
import argparse
import hashlib
import io
import json
import os
import signal
import select
import socket
import struct
import time
import threading
import subprocess
import wave
from pathlib import Path
from tts_worker import Handler, Server, speech_options

MODEL_SHA='c21aff98bd96d270160b62c253213b1f588b3e1bdd6168286f03f62b3c5fe4f3'
MAX_WAV=16*24000*2+44
HISTORY_SHA={
    'en_speaker_0':'d539d78a8327d9d312881b010009ffc9c91844ae75707116fcb532b99eb071c5',
    'en_speaker_1':'c4594da6645a2b2a9586b4557c3912248873948a95817b48840103df72f9af9a',
}

# Deliberately narrow English punctuation normalization. The legacy
# WordPiece implementation does not qualify arbitrary Unicode letters.
PUNCTUATION=str.maketrans({
    '\u2018': "'", '\u2019': "'", '\u201c': '"', '\u201d': '"',
    '\u2013': '-', '\u2014': '-', '\u2026': '...', '\u00a0': ' ',
    '\t': ' ', '\n': ' ', '\r': ' ',
})

def validate(voice,text,voices=("default",)):
    if voice not in voices or not isinstance(text,str) or len(text)>160:
        raise ValueError('Bark requires a configured voice and 1–160 normalized ASCII bytes')
    text=text.translate(PUNCTUATION)
    if not text.strip() or len(text)>160 or any(not 32<=ord(c)<=126 for c in text):
        raise ValueError('Bark requires 1–160 normalized ASCII bytes; unsupported Unicode')
    return text

class RequestDisconnected(BrokenPipeError):
    pass

def check_caller(caller):
    # The speech protocol uses one request per connection; readability after
    # the body means EOF or unexpected further data. Neither warrants work.
    if caller is not None and select.select([caller],[],[],0)[0]:
        raise RequestDisconnected('Speech caller disconnected or sent additional data')

class Engine:
    def __init__(self,worker,model,device,idle_seconds=30,history_dir=None):
        self.worker=Path(worker).resolve(strict=True)
        self.model=Path(model).resolve(strict=True)
        if device not in ('cpu','cuda-hybrid') or not self.worker.is_file() or not os.access(self.worker,os.X_OK) or not self.model.is_file():
            raise ValueError('Explicit local runtime, model and device required')
        self.device=device
        self.history_dir=Path(history_dir).resolve(strict=True) if history_dir else None
        self.voices=('default',*HISTORY_SHA) if self.history_dir else ('default',)
        if self.history_dir:self.verify_history()

        with self.model.open('rb') as f:
            if hashlib.file_digest(f,'sha256').hexdigest()!=MODEL_SHA:
                raise ValueError('Unqualified Bark Small Q4 model')
        self.identity=self.identity_of_model()
        if type(idle_seconds) is not int or not 1<=idle_seconds<=300:raise ValueError('Idle timeout must be 1–300 seconds')
        self.idle_seconds=idle_seconds
        self.child=None
        self.channel=None
        self.last_use=0.

    def verify_history(self):
        for voice,expected in HISTORY_SHA.items():
            p=self.history_dir/(voice+'.bhp')
            if not p.is_file() or p.stat().st_size>20000 or hashlib.sha256(p.read_bytes()).hexdigest()!=expected:
                raise ValueError('Unqualified history preset')

    def identity_of_model(self):
        s=self.model.stat()
        return s.st_dev,s.st_ino,s.st_size,s.st_mtime_ns,s.st_ctime_ns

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

    def sweep(self):
        if self.child is not None and time.monotonic()-self.last_use>=self.idle_seconds:self.close()

    def receive(self,n,deadline,caller=None):
        data=bytearray()
        while len(data)<n:
            remaining=deadline-time.monotonic()
            if remaining<=0:raise TimeoutError('Bark deadline')
            inputs=[self.channel] if caller is None else [self.channel,caller]
            ready,_,_=select.select(inputs,[],[],remaining)
            if caller is not None and caller in ready:
                raise RequestDisconnected('Speech caller disconnected')
            if self.channel not in ready:raise TimeoutError('Bark deadline')
            self.channel.settimeout(max(.001,deadline-time.monotonic()))
            block=self.channel.recv(n-len(data))
            if not block:raise EOFError('Bark child closed')
            data.extend(block)
        return bytes(data)

    def start(self,deadline,caller=None):
        if self.child is not None:
            if self.child.poll() is not None:raise RuntimeError('Native Bark child died')
            return
        self.channel,peer=socket.socketpair()
        try:
            if self.history_dir:self.verify_history()
            argv=[str(self.worker),str(self.model),self.device,'--resident']
            if self.history_dir:argv.append(str(self.history_dir))
            env=os.environ.copy()
            if (self.worker.parent/'notices'/'EULA-cuda.txt').is_file():
                if not all((self.worker.parent/name).is_file() for name in ('libcudart.so.12','libcublas.so.12','libcublasLt.so.12')):
                    raise ValueError('Packaged Bark CUDA runtime incomplete')
                env['LD_LIBRARY_PATH']=str(self.worker.parent)
            self.child=subprocess.Popen(argv,
                stdin=peer,stdout=peer,stderr=subprocess.DEVNULL,env=env)
        finally:peer.close()
        if self.receive(4,deadline,caller)!=(b'BRK2' if self.history_dir else b'BRK1'):raise RuntimeError('Bad native Bark handshake')

    def synthesize(self,model,voice,text,options,caller=None):
        if model!='bark':raise ValueError('Unsupported model')
        text=validate(voice,text,self.voices)
        options=speech_options(model,options)
        try:
            valid=self.identity_of_model()==self.identity
        except OSError:
            valid=False
        if not valid:
            self.close()
            raise RuntimeError('Model changed or missing; requalify and restart')
        check_caller(caller) # abandoned queued request must not retire an idle child
        deadline=time.monotonic()+39
        try:
            self.start(deadline,caller)
            header=f"{options['seed']} {options['temperature']} {options['fine_temperature']} {len(text)}"
            if self.history_dir:header+=f" {self.voices.index(voice)-1}"
            request=(header+'\n').encode()+text.encode('ascii')
            self.channel.settimeout(max(.001,deadline-time.monotonic()))
            check_caller(caller)
            self.channel.sendall(request)
            size,=struct.unpack('<I',self.receive(4,deadline,caller))
            if not 44<size<=MAX_WAV:raise RuntimeError('Invalid Bark frame')
            audio=self.receive(size,deadline,caller)
            self.validate_audio(audio)
        except RequestDisconnected:
            self.close()
            print('SOUND_BARK_CANCELLED',flush=True)
            raise
        except (OSError,EOFError,RuntimeError,ValueError,wave.Error) as exc:
            self.close()
            raise RuntimeError('Native Bark failed; no fallback or retry') from exc
        self.last_use=time.monotonic()
        print('SOUND_TTS_PROVIDER model=bark selected='+self.device,flush=True)
        return audio

    def synthesize_for_connection(self,model,voice,text,options,caller):
        return self.synthesize(model,voice,text,options,caller)

    @staticmethod
    def validate_audio(audio):
        with wave.open(io.BytesIO(audio)) as w:
            if (w.getframerate(),w.getnchannels(),w.getsampwidth())!=(24000,1,2) or not 2400<=w.getnframes()<=384000:
                raise RuntimeError('Invalid native output')
            if len(w.readframes(w.getnframes()))!=w.getnframes()*2:
                raise RuntimeError('Truncated native output')

class BarkHandler(Handler):
    def do_GET(self):
        if self.path=='/v1/voices':
            self.reply(200,json.dumps({'voices':self.server.engine.voices}).encode())
        else:super().do_GET()

def main():
    p=argparse.ArgumentParser()
    p.add_argument('--worker',type=Path,required=True)
    p.add_argument('--model',type=Path,required=True)
    p.add_argument('--device',choices=['cpu','cuda-hybrid'],required=True)
    p.add_argument('--socket',type=Path,required=True)
    p.add_argument('--history-dir',type=Path)
    p.add_argument('--idle-seconds',type=int,default=30,choices=range(1,301))
    p.add_argument('--parent-pid',type=int)
    a=p.parse_args()
    if a.parent_pid is not None:
        if a.parent_pid<=1 or os.getppid()!=a.parent_pid:
            p.error('Managed Bark owner unavailable')
        def watch_owner():
            while os.getppid()==a.parent_pid:
                time.sleep(.5)
            os._exit(1)
        threading.Thread(target=watch_owner,daemon=True).start()
    os.umask(0o077)
    parent=a.socket.parent
    if not parent.is_dir() or parent.is_symlink() or parent.stat().st_uid!=os.getuid() or parent.stat().st_mode&0o077:
        raise SystemExit('Private owner-only runtime directory required')
    if a.socket.exists() or a.socket.is_symlink():
        raise SystemExit('Socket already exists; refusing overwrite')
    engine=Engine(a.worker,a.model,a.device,a.idle_seconds,a.history_dir)
    with Server(str(a.socket),BarkHandler) as server:
        server.engine=engine
        os.chmod(a.socket,0o600)
        print('SOUND_BARK_READY device='+a.device,flush=True)
        # SIGTERM exits the owner; the native child uses parent-death cleanup.
        def stop(*_):raise SystemExit(0)
        signal.signal(signal.SIGTERM,stop)
        try:server.serve_forever()
        finally:
            engine.close()
            a.socket.unlink(missing_ok=True)

if __name__=='__main__':main()
