#!/usr/bin/env python3
"""Explicit same-user local Scylla v2 backend for Sound. No network/downloads."""
import argparse
import io
import os
from pathlib import Path
import stat
import sys
import tempfile
import wave

from tts_worker import Handler, Server, speech_options


def mixture_weights(options,axis):
    """Nested convex interpolation, preserving the original A/B control."""
    b=options[axis]
    weights=(1-b,b)
    for suffix in (("_c","_d") if options["mode"]=="quartet" else ("_c",) if options["mode"]=="trio" else ()):
        w=options[axis+suffix]
        weights=tuple(x*(1-w) for x in weights)+(w,)
    return weights


class ScyllaEngine:
    """One resident dynamic preview session, initialized on first request."""
    def __init__(self,bundle,library,design_dir,preview_dir,*,threads=2):
        from scyllasband.voice_studio import source_voices
        self.bundle=Path(bundle).resolve(strict=True)
        self.library=Path(library).resolve(strict=True)
        self.design_dir=Path(design_dir).resolve(strict=True)
        if not self.design_dir.is_dir():raise ValueError("Design directory required")
        self.preview_dir=Path(preview_dir)
        self.voices=source_voices(self.bundle)
        self.threads=threads
        self.preview=None
        if not 1<=threads<=16:raise ValueError("Use 1–16 threads")

    def _asset(self,name,limit):
        # The request may select a local JSON file, never a model, executable,
        # Python import or arbitrary file outside the configured design root.
        if not name or "\0" in name:raise ValueError("Choose a JSON file")
        try:path=(self.design_dir/name).resolve(strict=True)
        except OSError as exc:raise ValueError("Missing or inaccessible JSON asset") from exc
        if not path.is_relative_to(self.design_dir) or path.suffix.lower()!=".json":
            raise ValueError("JSON file must be inside the configured design directory")
        info=path.stat()
        if not stat.S_ISREG(info.st_mode) or not 0<info.st_size<=limit:
            raise ValueError("Invalid JSON asset")
        return path

    def synthesize(self,model,voice,text,options=None):
        import numpy as np
        from scyllasband import SynthesisRequest
        from scyllasband.dynamic_conditioning import DynamicPreview
        from scyllasband.voice_blend import Blend, Mixture
        from scyllasband.voice_studio import DesignBook,mixture_languages
        from scyllasband.voice_style import VoiceStyle,STYLE_PRESETS,load_style,apply_style
        if model!="scylla" or voice not in self.voices or not isinstance(text,str) or not text.strip() or "\0" in text or len(text.encode())>600:
            raise ValueError("Invalid Scylla speech request")
        o=speech_options(model,{} if options is None else options)
        if o["mode"]=="recipe":
            book=DesignBook.load(self._asset(o["recipe"],65536))
            design=next((b for b in book.blends if b.name==o["design"]),None)
            if design is None:raise ValueError("Design not found in recipe")
        elif o["mode"]=="blend":
            design=Blend("sound-blend",voice,o["parent_b"],o["blend"],
                         **({k:o[k] for k in ("identity","prosody","vocoder")} if o["independent"] else {}))
            DesignBook([design])
        elif o["mode"] in ("trio","quartet"):
            parents=(voice,o["parent_b"],o["parent_c"])
            if o["mode"]=="quartet":parents+=(o["parent_d"],)
            design=Mixture("sound-mixture",parents,mixture_weights(o,"blend"),
                           **({k:mixture_weights(o,k) for k in ("identity","prosody","vocoder")} if o["independent"] else {}))
            DesignBook([design])
        else:
            # Exact one-hot endpoint; pick a compatible second trained parent.
            lang=self.voices[voice]["default_language"] if o["language"]=="auto" else o["language"]
            other=next((v for v,info in self.voices.items() if v!=voice and lang in info["languages"]),None)
            if other is None:raise ValueError("No compatible trained reference")
            design=Blend("sound-trained",voice,other,0)
        common=mixture_languages(self.voices,design)
        default=self.voices[design.a]["default_language"]
        lang=(default if default in common else common[0]) if common and o["language"]=="auto" else o["language"]
        if lang not in common:raise ValueError("Unsupported shared language")
        if o["style"]=="File":
            style=load_style(self._asset(o["style_file"],4096))
        elif o["style"]=="Custom":
            style=VoiceStyle(**{k:o[k] for k in ("energy","tension","valence","assertiveness","pitch","weight","resonance","air")})
        else:
            style=STYLE_PRESETS[o["style"]]
        if self.preview is None:
            self.preview=DynamicPreview(self.bundle,self.library,self.preview_dir,threads=self.threads)
        result=self.preview.render(design,SynthesisRequest(text,design.a,language=lang,seed=o["seed"],steps=o["steps"],
                         sampler="heun",speed=o["speed"],delivery=style.delivery()))
        audio=apply_style(result.audio,result.sample_rate,style)
        if result.sample_rate!=24000 or audio.ndim!=1 or not 0<audio.size<=24000*90 or not np.isfinite(audio).all():
            raise ValueError("Invalid bounded speech output")
        pcm=np.rint(np.clip(audio,-1,1)*32767).astype("<i2")
        if not np.any(pcm):raise ValueError("Silent speech output")
        out=io.BytesIO()
        with wave.open(out,"wb") as f:
            f.setparams((1,2,24000,0,"NONE","not compressed"))
            f.writeframes(pcm.tobytes())
        return out.getvalue()

    def close(self):
        if self.preview is not None:
            self.preview.close()
            self.preview=None

    def __enter__(self):return self
    def __exit__(self,*_):self.close()


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for key in ("bundle","library","design-dir","socket"):p.add_argument("--"+key,type=Path,required=True)
    p.add_argument("--threads",type=int,default=2)
    a=p.parse_args()
    os.umask(0o077)
    parent=a.socket.parent
    if not parent.is_dir() or parent.is_symlink() or parent.stat().st_uid!=os.getuid() or parent.stat().st_mode&0o077:
        raise SystemExit("Private owner-only runtime directory required")
    if a.socket.exists() or a.socket.is_symlink():raise SystemExit("Socket already exists; refusing overwrite")
    with tempfile.TemporaryDirectory(prefix="scylla-preview-",dir=parent) as tmp:
        with ScyllaEngine(a.bundle,a.library,a.design_dir,Path(tmp)/"model",threads=a.threads) as engine:
            with Server(str(a.socket),Handler) as server:
                server.engine=engine
                os.chmod(a.socket,0o600)
                print("SOUND_SCYLLA_WORKER_READY",flush=True)
                try:server.serve_forever()
                finally:a.socket.unlink(missing_ok=True)


if __name__=="__main__":main()
