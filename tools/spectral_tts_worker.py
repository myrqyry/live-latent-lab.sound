#!/usr/bin/env python3
"""Private same-user Sound worker for an explicitly configured spectral renderer."""
import argparse
import io
import os
from pathlib import Path
import subprocess
import tempfile
import wave
from tts_worker import Handler, Server, speech_options

MAX_WAV = 44 + 48000 * 30 * 2

class SpectralEngine:
    def __init__(self, renderer, bank, dictionary):
        self.renderer = renderer.resolve(strict=True)
        self.bank = bank.resolve(strict=True)
        self.dictionary = dictionary.resolve(strict=True)
        if not self.renderer.is_file() or not os.access(self.renderer, os.X_OK):
            raise ValueError("Renderer must be a local executable")
        for path, maximum in ((self.bank,256*1024*1024),(self.dictionary,16*1024*1024)):
            if not path.is_file() or not 0 < path.stat().st_size <= maximum:
                raise ValueError("Invalid local asset")

    def synthesize(self, model, voice, text, options=None):
        if model != "spectral" or voice != "default" or not isinstance(text,str) or not text.strip() or "\x00" in text or len(text.encode())>96:
            raise ValueError("Invalid spectral request")
        options=speech_options(model,{} if options is None else options)
        mode="smooth-schwa" if options["approximate_schwa"] else "smooth"
        with tempfile.TemporaryDirectory(prefix="sound-spectral-") as folder:
            output=Path(folder)/"speech.wav"
            try:
                result=subprocess.run([str(self.renderer),str(self.bank),str(self.dictionary),
                    str(options["pitch_ratio"]),str(options["speed"]),mode,text,str(output)],
                    stdin=subprocess.DEVNULL,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,
                    timeout=15,check=False)
            except subprocess.TimeoutExpired as exc:
                raise RuntimeError("Spectral renderer timed out") from exc
            if result.returncode!=0:
                raise ValueError("Spectral renderer rejected request")
            if not output.is_file() or not 44<output.stat().st_size<=MAX_WAV:
                raise RuntimeError("Invalid spectral output size")
            data=output.read_bytes()
            with wave.open(io.BytesIO(data),"rb") as w:
                if (w.getframerate(),w.getnchannels(),w.getsampwidth())!=(48000,1,2) or not 0<w.getnframes()<=48000*30:
                    raise RuntimeError("Invalid spectral WAV format")
                pcm=w.readframes(w.getnframes())
                if len(pcm)!=w.getnframes()*2 or not any(pcm):
                    raise RuntimeError("Truncated or silent spectral output")
            return data

def main():
    p=argparse.ArgumentParser(description=__doc__)
    for key in ("renderer","bank","dictionary","socket"):p.add_argument("--"+key,type=Path,required=True)
    args=p.parse_args()
    engine=SpectralEngine(args.renderer,args.bank,args.dictionary)
    os.umask(0o077)
    parent=args.socket.parent
    if not parent.is_dir() or parent.is_symlink() or parent.stat().st_uid!=os.getuid() or parent.stat().st_mode&0o077:
        raise SystemExit("Private owner-only runtime directory required")
    if args.socket.exists() or args.socket.is_symlink():
        raise SystemExit("Socket already exists; refusing overwrite")
    with Server(str(args.socket),Handler) as server:
        server.engine=engine
        os.chmod(args.socket,0o600)
        print("SOUND_SPECTRAL_WORKER_READY",flush=True)
        try:server.serve_forever()
        finally:args.socket.unlink(missing_ok=True)

if __name__=="__main__":main()
