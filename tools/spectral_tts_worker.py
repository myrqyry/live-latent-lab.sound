#!/usr/bin/env python3
"""Private same-user Sound worker for an explicitly configured spectral renderer."""
import argparse
import io
import os
from pathlib import Path
import subprocess
import tempfile
import threading
import time
import wave
from tts_worker import Handler, Server, speech_options

MAX_WAV = 44 + 48000 * 30 * 2

class SpectralEngine:
    def __init__(self, renderer, bank, dictionary, pitched_renderer=None, gotrax_bank=None):
        self.renderer = renderer.resolve(strict=True)
        self.bank = bank.resolve(strict=True)
        self.dictionary = dictionary.resolve(strict=True)
        self.pitched_renderer = pitched_renderer.resolve(strict=True) if pitched_renderer else None
        if self.pitched_renderer is not None and (not self.pitched_renderer.is_file() or not os.access(self.pitched_renderer, os.X_OK)):
            raise ValueError("Pitched renderer must be a local executable")
        if not self.renderer.is_file() or not os.access(self.renderer, os.X_OK):
            raise ValueError("Renderer must be a local executable")
        self.banks = {"default": self.bank}
        if gotrax_bank is not None:
            self.banks["gotrax"] = gotrax_bank.resolve(strict=True)
        for path, maximum in [(path,256*1024*1024) for path in self.banks.values()] + [(self.dictionary,16*1024*1024)]:
            if not path.is_file() or not 0 < path.stat().st_size <= maximum:
                raise ValueError("Invalid local asset")

    def synthesize(self, model, voice, text, options=None):
        if model not in ("spectral","spectral_vocal") or not isinstance(voice,str) or voice not in self.banks or not isinstance(text,str) or not text.strip() or "\x00" in text:
            raise ValueError("Invalid spectral request")
        bank=self.banks[voice]
        options=speech_options(model,{} if options is None else options)
        vocal=model=="spectral_vocal"
        if len(text.encode())>(4096 if vocal else 96):
            raise ValueError("Input exceeds spectral bounds")
        if vocal and self.pitched_renderer is None:
            raise ValueError("Pitched renderer not configured")
        with tempfile.TemporaryDirectory(prefix="sound-spectral-") as folder:
            output=Path(folder)/"speech.wav"
            try:
                if vocal:
                    score=text
                    if options["mode"]=="lyrics":
                        if len(text.encode())>600 or not options["melody"].strip():
                            raise ValueError("Lyrics mode requires a bounded melody")
                        mode="melody-schwa" if options["approximate_schwa"] else "melody"
                        plan=subprocess.run([str(self.renderer),str(bank),str(self.dictionary),
                            "196",str(options["speed"]),mode,text,options["melody"]],
                            stdin=subprocess.DEVNULL,stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,
                            timeout=15,check=False)
                        if plan.returncode!=0 or len(plan.stdout)>65536:
                            raise ValueError("Spectral melody planning failed")
                        lines=[line[6:] for line in plan.stdout.decode("utf-8").splitlines() if line.startswith("SCORE ")]
                        if len(lines)!=1 or not 0<len(lines[0].encode())<=4096:
                            raise ValueError("Invalid score response")
                        score=lines[0]
                    elif options["melody"] or options["approximate_schwa"] or options["speed"]!=1.:
                        raise ValueError("Lyrics options do not apply to explicit scores")
                    args=[str(self.pitched_renderer),str(bank),score,str(output)]
                else:
                    mode="smooth-schwa" if options["approximate_schwa"] else "smooth"
                    args=[str(self.renderer),str(bank),str(self.dictionary),
                        str(options["pitch_ratio"]),str(options["speed"]),mode,text,str(output)]
                result=subprocess.run(args,stdin=subprocess.DEVNULL,stdout=subprocess.DEVNULL,
                    stderr=subprocess.DEVNULL,timeout=15,check=False)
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
    p.add_argument("--pitched-renderer",type=Path)
    p.add_argument("--gotrax-bank",type=Path,help="Optional private Gotrax spectral bank")
    p.add_argument("--parent-pid",type=int)
    args=p.parse_args()
    if args.parent_pid is not None:
        if args.parent_pid<=1 or os.getppid()!=args.parent_pid:
            p.error("Managed Spectral owner unavailable")
        def watch_owner():
            while os.getppid()==args.parent_pid:
                time.sleep(.5)
            os._exit(1)
        threading.Thread(target=watch_owner,daemon=True).start()

    engine=SpectralEngine(args.renderer,args.bank,args.dictionary,args.pitched_renderer,args.gotrax_bank)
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
