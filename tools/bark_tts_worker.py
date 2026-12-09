#!/usr/bin/env python3
"""Private local Bark endpoint; one bounded native child per utterance."""
import argparse
import hashlib
import io
import os
import signal
import stat
import subprocess
import wave
from pathlib import Path
from tts_worker import Handler, Server, speech_options

MODEL_SHA='c21aff98bd96d270160b62c253213b1f588b3e1bdd6168286f03f62b3c5fe4f3'
MAX_WAV=16*24000*2+44

def validate(voice,text):
    if voice!='default' or not isinstance(text,str) or not text.strip() or len(text)>160 or any(not 32<=ord(c)<=126 for c in text):
        raise ValueError('Bark requires an unconditioned voice and 1–160 printable ASCII bytes')

class Engine:
    def __init__(self,worker,model,device):
        self.worker=Path(worker).resolve(strict=True)
        self.model=Path(model).resolve(strict=True)
        if device not in ('cpu','cuda-hybrid') or not self.worker.is_file() or not os.access(self.worker,os.X_OK) or not self.model.is_file():
            raise ValueError('Explicit local runtime, model and device required')
        self.device=device
        with self.model.open('rb') as f:
            if hashlib.file_digest(f,'sha256').hexdigest()!=MODEL_SHA:
                raise ValueError('Unqualified Bark Small Q4 model')
        self.identity=self.identity_of_model()

    def identity_of_model(self):
        s=self.model.stat()
        return s.st_dev,s.st_ino,s.st_size,s.st_mtime_ns,s.st_ctime_ns

    def synthesize(self,model,voice,text,options):
        if model!='bark':raise ValueError('Unsupported model')
        validate(voice,text)
        options=speech_options(model,options)
        if self.identity_of_model()!=self.identity:
            raise RuntimeError('Model changed; requalify and restart')
        p=subprocess.run([str(self.worker),str(self.model),self.device,str(options['seed']),
                          str(options['temperature']),str(options['fine_temperature'])],
                         input=text.encode('ascii'),stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,
                         timeout=39,check=False)
        if p.returncode or len(p.stdout)>MAX_WAV:
            raise RuntimeError('Native Bark failed; no fallback')
        with wave.open(io.BytesIO(p.stdout)) as w:
            if (w.getframerate(),w.getnchannels(),w.getsampwidth())!=(24000,1,2) or not 2400<=w.getnframes()<=384000:
                raise RuntimeError('Invalid native output')
            if len(w.readframes(w.getnframes()))!=w.getnframes()*2:
                raise RuntimeError('Truncated native output')
        print('SOUND_TTS_PROVIDER model=bark selected='+self.device,flush=True)
        return p.stdout

def main():
    p=argparse.ArgumentParser()
    p.add_argument('--worker',type=Path,required=True)
    p.add_argument('--model',type=Path,required=True)
    p.add_argument('--device',choices=['cpu','cuda-hybrid'],required=True)
    p.add_argument('--socket',type=Path,required=True)
    a=p.parse_args()
    os.umask(0o077)
    parent=a.socket.parent
    if not parent.is_dir() or parent.is_symlink() or parent.stat().st_uid!=os.getuid() or parent.stat().st_mode&0o077:
        raise SystemExit('Private owner-only runtime directory required')
    if a.socket.exists() or a.socket.is_symlink():
        raise SystemExit('Socket already exists; refusing overwrite')
    engine=Engine(a.worker,a.model,a.device)
    with Server(str(a.socket),Handler) as server:
        server.engine=engine
        os.chmod(a.socket,0o600)
        print('SOUND_BARK_READY device='+a.device,flush=True)
        # SIGTERM exits the owner; the native child uses parent-death cleanup.
        def stop(*_):raise SystemExit(0)
        signal.signal(signal.SIGTERM,stop)
        try:server.serve_forever()
        finally:a.socket.unlink(missing_ok=True)

if __name__=='__main__':main()
