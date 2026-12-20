#!/usr/bin/env python3
"""Explicit same-user local Scylla v2/v4 backend for Sound. No network/downloads."""
import argparse
import io
import json
import re
import os
from pathlib import Path
import stat
import signal
import threading
import time
import shutil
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
    """Resident native sessions, initialized on first request."""
    def __init__(self,bundle,library,design_dir,preview_dir,*,threads=2,generation="v2"):
        from scyllasband.voice_studio import source_voices
        from scyllasband.studio_preview import ClipCache
        self.bundle=Path(bundle).resolve(strict=True)
        self.library=Path(library).resolve(strict=True)
        self.design_dir=Path(design_dir).resolve(strict=True)
        if not self.design_dir.is_dir():raise ValueError("Design directory required")
        self.preview_dir=Path(preview_dir)
        self.voices=source_voices(self.bundle)
        self.threads=threads
        self.preview=None
        if generation not in ("v2","v4"):raise ValueError("Unknown Scylla generation")
        self.generation=generation
        contract=json.loads((self.bundle/"manifest.json").read_text()).get("controls",{}).get("graph_input_contract","")
        if (generation=="v4") != (contract=="scyllasband_measured_controls_v4"):
            raise ValueError("Scylla generation does not match configured model")
        self._base_runtime=None
        self._blend_runtime=None
        self._blend_key=None
        self._owned_blend=None
        self._audition_cache=ClipCache(max_bytes=16*1024*1024,max_entries=48)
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
        from scyllasband.voice_blend import Blend, Mixture
        from scyllasband.voice_studio import DesignBook,mixture_languages
        from scyllasband.voice_style import VoiceStyle,STYLE_PRESETS,load_style
        if model!="scylla" or voice not in self.voices or not isinstance(text,str) or not text.strip() or "\0" in text or len(text.encode())>600:
            raise ValueError("Invalid Scylla speech request")
        o=speech_options(model,{} if options is None else options)
        if o["generation"]!=self.generation:
            raise ValueError("Requested Scylla generation does not match worker")
        if self.generation=="v2" and o["punctuation_pause_ms"]:
            raise ValueError("Punctuation timing requires the v4 worker")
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
            if self.generation=="v4":
                style=VoiceStyle(intensity=None if o["auto_intensity"] else o["intensity"],
                                 pace=None if o["auto_pace"] else o["pace"],
                                 pitch=None if o["auto_pitch"] else o["model_pitch"],
                                 **{k:o[k] for k in ("weight","resonance","air")})
            else:
                style=VoiceStyle(**{k:o[k] for k in ("energy","tension","valence","assertiveness","pitch","weight","resonance","air")})
        else:
            style=STYLE_PRESETS[o["style"]]
        return self._render(design,lang,text,o["seed"],o["steps"],o["speed"],style, o["punctuation_pause_ms"])

    def _v4_render(self,design,lang,text,seed,steps,speed,style,punctuation_pause_ms):
        from dataclasses import replace
        from scyllasband.native import NativeRuntime,load_library
        from scyllasband.voice_blend import AXES,parents_of,parent_weights,build_bundle
        parents=parents_of(design)
        ratios=tuple(parent_weights(design,axis) for axis in AXES)
        endpoint=next((v for i,v in enumerate(parents) if all(row[i]==1 for row in ratios)),None)
        def open_runtime(path):
            return NativeRuntime(path,backend="litert",library=load_library("litert",self.library),threads=self.threads)
        if endpoint is not None:
            if self._base_runtime is None:self._base_runtime=open_runtime(self.bundle)
            runtime,voice=self._base_runtime,endpoint
        else:
            key=(parents,ratios)
            if self._blend_key!=key:
                self._close_blend()
                # Use the explicitly configured private directory. Only our own
                # temporary bundle is removed, never an existing user asset.
                self.preview_dir.mkdir(parents=True,exist_ok=True)
                source_bytes=sum(p.stat().st_size for p in self.bundle.rglob("*") if p.is_file() and ".cache" not in p.relative_to(self.bundle).parts)
                if shutil.disk_usage(self.preview_dir).free < 2*source_bytes+128*1024**2+2*1024**3:
                    raise OSError("Insufficient disk space for v4 preview")
                self._owned_blend=Path(tempfile.mkdtemp(prefix="blend-",dir=self.preview_dir))
                path=self._owned_blend/"bundle"
                try:
                    build_bundle(self.bundle,path,[replace(design,name="sound-v4-preview")])
                    self._blend_runtime=open_runtime(path)
                except BaseException:
                    self._close_blend()
                    raise
                self._blend_key=key
            runtime,voice=self._blend_runtime,"sound-v4-preview"
        return runtime.render_records([dict(text=text,voice=voice,language=lang,delivery=style.delivery())],
                    seed=seed,steps=steps,sampler="heun",speed=speed,punctuation_pause_ms=punctuation_pause_ms)

    def _close_blend(self):
        runtime,path=self._blend_runtime,self._owned_blend
        self._blend_runtime=None
        self._blend_key=None
        self._owned_blend=None
        try:
            if runtime is not None:runtime.close()
        finally:
            if path is not None:
                try:shutil.rmtree(path)
                except FileNotFoundError:pass

    def _render(self,design,lang,text,seed=5,steps=4,speed=1.,style=None,punctuation_pause_ms=0):
        import numpy as np
        from scyllasband.runtime import SynthesisRequest
        from scyllasband.voice_style import VoiceStyle,apply_style
        style=style or VoiceStyle()
        if self.generation=="v4":
            result=self._v4_render(design,lang,text,seed,steps,speed,style,punctuation_pause_ms)
        else:
            from scyllasband.dynamic_conditioning import DynamicPreview
            if self.preview is None:
                self.preview=DynamicPreview(self.bundle,self.library,self.preview_dir,threads=self.threads)
            result=self.preview.render(design,SynthesisRequest(text,design.a,language=lang,seed=seed,steps=steps,
                             sampler="heun",speed=speed,delivery=style.delivery()))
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

    def _design(self,raw):
        from scyllasband.voice_blend import Mixture,Blend
        from scyllasband.voice_studio import DesignBook
        if not isinstance(raw,dict):raise ValueError("Design object required")
        b=Mixture(**raw) if "parents" in raw else Blend(**raw)
        DesignBook([b])
        return b

    def _audition_inputs(self,obj):
        from scyllasband.voice_blend import LANGUAGES
        lang,text=obj["language"],obj["text"]
        if lang not in LANGUAGES or not isinstance(text,str) or not text.strip() or "\0" in text or len(text.encode())>300:
            raise ValueError("Choose a locale and 1–300 UTF-8 bytes")
        return lang,text

    def discover(self,obj):
        from scyllasband.voice_studio import discover_voices
        from scyllasband.voice_preferences import PreferenceProfile,guided_discovery
        if not isinstance(obj,dict) or set(obj)-{"language","text","count","parent_count","seed","alpha","profile"}:
            raise ValueError("Unknown discovery option")
        lang,text=self._audition_inputs(obj)
        count=obj["count"]
        if type(count) is not int or not 1<=count<=6:raise ValueError("Choose 1–6 candidates")
        opts=dict(count=count,parent_count=obj["parent_count"],seed=obj["seed"],alpha=obj["alpha"])
        profile=obj.get("profile","")
        if profile:
            rows=guided_discovery(self.voices,lang,PreferenceProfile.load(self._asset(profile,1024*1024)),**opts)
        else:rows=discover_voices(self.voices,lang,**opts)
        return self._measure_batch(rows,lang,text)

    def _explorer_clip(self,design,lang,text,style=None):
        # Explorer only: fixed seed/steps/speed; discovery remains neutral.
        # Live TTS continues to render independently and does not retain
        # utterances in this cache. Use the qualified Studio cache contract.
        from scyllasband.voice_studio import PreviewSpec
        from scyllasband.studio_preview import clip_key
        from scyllasband.voice_style import VoiceStyle
        style=style or VoiceStyle()
        key=clip_key(PreviewSpec(text,lang,style=style),design)
        data=self._audition_cache.get(key)
        if data is None:
            data=self._render(design,lang,text,style=style)
            self._audition_cache.put(key,data)
        return data

    def _measure_batch(self,rows,lang,text):
        from scyllasband.voice_blend import blend_record
        from scyllasband.voice_explorer import measure_audio,contrast_order
        import numpy as np
        results={}
        for b in rows:
            audio=self._explorer_clip(b,lang,text)
            with wave.open(io.BytesIO(audio),"rb") as f:
                x=np.frombuffer(f.readframes(f.getnframes()),dtype="<i2").astype(np.float32)/32768
            results[b.name]={"design":blend_record(b),"metrics":measure_audio(x,24000)}
        order=contrast_order({k:v["metrics"] for k,v in results.items()})
        return {"language":lang,"text":text,"candidates":[results[k] for k in order]}

    def explore_variations(self,obj):
        from scyllasband.voice_explorer import variations
        from scyllasband.voice_studio import mixture_languages
        if not isinstance(obj,dict) or set(obj)!={"design","language","text","count","seed","radius"}:
            raise ValueError("Invalid variation request")
        lang,text=self._audition_inputs(obj)
        b=self._design(obj["design"])
        if lang not in mixture_languages(self.voices,b):raise ValueError("Unsupported shared locale")
        if type(obj["count"]) is not int or not 1<=obj["count"]<=6:raise ValueError("Choose 1–6 candidates")
        rows=variations(b,count=obj["count"],seed=obj["seed"],radius=obj["radius"])
        return self._measure_batch(rows,lang,text)

    def _collection_report(self,path,book):
        from scyllasband.voice_blend import blend_record
        from scyllasband.voice_studio import mixture_languages
        return {"collection":str(path),"count":len(book.blends),
                "entries":[{"design":blend_record(b),"locales":mixture_languages(self.voices,b)}
                           for b in book.blends]}

    def review_collection(self,obj):
        from scyllasband.voice_studio import DesignBook
        if not isinstance(obj,dict) or set(obj)!={"collection"} or not isinstance(obj["collection"],str):
            raise ValueError("Invalid collection review")
        path=self._asset(obj["collection"],65536)
        return self._collection_report(path,DesignBook.load(path))

    def edit_collection(self,obj):
        from dataclasses import replace
        from scyllasband.voice_studio import DesignBook,mixture_languages
        if not isinstance(obj,dict):raise ValueError("Invalid collection edit")
        action=obj.get("action")
        fields={"add":{"design"},"remove":{"id"},"rename":{"id","new_id"},"replace":{"id","design"}}
        if action not in fields or set(obj)!={"collection","name","action"}|fields[action]:
            raise ValueError("Invalid collection edit")
        name=obj["name"]
        if not isinstance(name,str) or not re.fullmatch(r"[a-zA-Z0-9_-]{1,64}\.json",name):
            raise ValueError("Choose a new JSON filename")
        previous=obj["collection"]
        if not isinstance(previous,str):raise ValueError("Invalid collection path")
        rows=list(DesignBook.load(self._asset(previous,65536)).blends) if previous else []
        if action=="add":
            b=self._design(obj["design"])
            if not mixture_languages(self.voices,b):raise ValueError("No common locale")
            rows.append(b)
        else:
            i=next((i for i,b in enumerate(rows) if b.name==obj["id"]),None)
            if i is None:raise ValueError("Design not found")
            if action=="remove":rows.pop(i)
            elif action=="rename":rows[i]=replace(rows[i],name=obj["new_id"])
            else:
                b=self._design(obj["design"])
                if b.name!=rows[i].name:raise ValueError("Use Rename to change the voice ID")
                if not mixture_languages(self.voices,b):raise ValueError("No common locale")
                rows[i]=b
        book=DesignBook(rows)
        path=self.design_dir/name
        book.save(path)
        return self._collection_report(path,book)

    def export_collection(self,obj):
        from scyllasband.voice_studio import DesignBook
        from scyllasband.voice_blend import build_bundle
        if not isinstance(obj,dict) or set(obj)!={"collection","name"} or not isinstance(obj["collection"],str):
            raise ValueError("Invalid collection export")
        name=obj["name"]
        if not isinstance(name,str) or not re.fullmatch(r"[a-zA-Z0-9_-]{1,64}",name):
            raise ValueError("Choose a new bundle directory name")
        book=DesignBook.load(self._asset(obj["collection"],65536))
        if not book.blends:raise ValueError("Choose a nonempty collection")
        root=self.design_dir/"exports"
        if root.is_symlink() or (root.exists() and not root.is_dir()):
            raise ValueError("Export directory must be a real directory")
        path=root/name
        if path.exists() or path.is_symlink():raise FileExistsError("Export already exists")
        # Conservative estimate includes temporary graph rewrites and leaves
        # headroom on the destination filesystem. Never evict user assets.
        source_bytes=sum(p.stat().st_size for p in self.bundle.rglob("*")
                         if p.is_file() and ".cache" not in p.relative_to(self.bundle).parts)
        need=2*source_bytes+128*1024**2+2*1024**3
        if shutil.disk_usage(root if root.exists() else self.design_dir).free<need:
            raise OSError("Insufficient disk space for export with 2 GiB reserve")
        root.mkdir(mode=0o700,exist_ok=True)
        build_bundle(self.bundle,path,book.blends)
        return {"bundle":str(path),"voices":len(self.voices)+len(book.blends)}

    def render_collection(self,obj):
        from scyllasband.voice_studio import DesignBook,mixture_languages
        if not isinstance(obj,dict) or set(obj)!={"collection","id","language","text"}:
            raise ValueError("Invalid collection audition")
        path=self._asset(obj["collection"],65536)
        book=DesignBook.load(path)
        b=next((b for b in book.blends if b.name==obj["id"]),None)
        lang,text=self._audition_inputs(obj)
        if b is None or lang not in mixture_languages(self.voices,b):
            raise ValueError("Design not found or unsupported locale")
        return {**self._measure_batch([b],lang,text),"recipe":str(path)}

    def review_profile(self,obj):
        """Inspect a portable profile without touching synthesis state."""
        from scyllasband.voice_preferences import PreferenceProfile
        from scyllasband.voice_blend import blend_record
        if not isinstance(obj,dict) or set(obj)!={"profile"} or not isinstance(obj["profile"],str):
            raise ValueError("Invalid profile review")
        path=self._asset(obj["profile"],1024*1024)
        profile=PreferenceProfile.load(path)
        return {"profile":str(path),"count":len(profile.entries),
                "entries":[{"design":blend_record(e.blend),"locale":e.locale,"value":e.value}
                           for e in profile.entries]}

    def rate_design(self,obj):
        from scyllasband.voice_preferences import PreferenceProfile
        from scyllasband.voice_studio import mixture_languages
        if not isinstance(obj,dict) or set(obj)!={"design","language","value","profile","name"}:
            raise ValueError("Invalid feedback request")
        b=self._design(obj["design"])
        lang=obj["language"]
        if obj["value"]!=0 and lang not in mixture_languages(self.voices,b):raise ValueError("Unsupported shared locale")
        name=obj["name"]
        if not isinstance(name,str) or not re.fullmatch(r"[a-zA-Z0-9_-]{1,64}\.json",name):raise ValueError("Choose a new JSON filename")
        previous=obj["profile"]
        if not isinstance(previous,str):raise ValueError("Invalid profile path")
        profile=PreferenceProfile.load(self._asset(previous,1024*1024)) if previous else PreferenceProfile()
        profile.rate(b,lang,obj["value"])
        path=self.design_dir/name
        profile.save(path)
        return {**self.review_profile({"profile":str(path)}),"rating":profile.rating(b,lang)}

    def audition(self,obj):
        from scyllasband.voice_studio import mixture_languages
        from scyllasband.voice_style import STYLE_PRESETS
        required={"design","language","text"}
        if not isinstance(obj,dict) or not required<=set(obj)<=required|{"style"}:
            raise ValueError("Invalid audition")
        preset=obj.get("style","Neutral")
        if not isinstance(preset,str) or preset not in STYLE_PRESETS:
            raise ValueError("Choose a built-in audition style")
        lang,text=self._audition_inputs(obj)
        b=self._design(obj["design"])
        if lang not in mixture_languages(self.voices,b):raise ValueError("Unsupported shared locale")
        return self._explorer_clip(b,lang,text,STYLE_PRESETS[preset])

    def save_design(self,obj):
        from scyllasband.voice_studio import DesignBook,mixture_languages
        if not isinstance(obj,dict) or set(obj)!={"design","name"}:raise ValueError("Invalid save request")
        name=obj["name"]
        if not isinstance(name,str) or not re.fullmatch(r"[a-zA-Z0-9_-]{1,64}\.json",name):raise ValueError("Choose a new JSON filename")
        b=self._design(obj["design"])
        if not mixture_languages(self.voices,b):raise ValueError("No common locale")
        path=self.design_dir/name
        DesignBook([b]).save(path)
        return {"recipe":str(path),"design":b.name}

    def close(self):
        from scyllasband.studio_preview import ClipCache
        self._audition_cache=ClipCache(max_bytes=16*1024*1024,max_entries=48)
        if self.preview is not None:
            self.preview.close()
            self.preview=None
        if self._base_runtime is not None:
            self._base_runtime.close()
            self._base_runtime=None
        self._close_blend()

    def __enter__(self):return self
    def __exit__(self,*_):self.close()


class ScyllaHandler(Handler):
    def do_POST(self):
        routes={"/v1/scylla/discover":("discover","application/json"),
                "/v1/scylla/audition":("audition","audio/wav"),
                "/v1/scylla/save":("save_design","application/json"),
                "/v1/scylla/variations":("explore_variations","application/json"),
                "/v1/scylla/rate":("rate_design","application/json"),
                "/v1/scylla/profile":("review_profile","application/json"),
                "/v1/scylla/collection":("review_collection","application/json"),
                "/v1/scylla/collection/edit":("edit_collection","application/json"),
                "/v1/scylla/collection/render":("render_collection","application/json"),
                "/v1/scylla/collection/export":("export_collection","application/json")}
        if self.path not in routes:return super().do_POST()
        try:
            n=int(self.headers.get("Content-Length","0"))
            if not 0<n<=8192:raise ValueError("Invalid request size")
            obj=json.loads(self.rfile.read(n))
            method,mime=routes[self.path]
            result=getattr(self.server.engine,method)(obj)
            data=result if mime=="audio/wav" else json.dumps(result,allow_nan=False).encode()
            self.reply(200,data,mime)
        except (BrokenPipeError,ConnectionResetError):return
        except Exception as exc:
            print("SOUND_SCYLLA_EXPLORER_ERROR",type(exc).__name__,flush=True)
            try:self.reply(409 if isinstance(exc,FileExistsError) else 400 if isinstance(exc,(ValueError,KeyError,TypeError)) else 503,b'{"error":"Scylla explorer request failed"}')
            except OSError:pass


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for key in ("bundle","library","design-dir","socket"):p.add_argument("--"+key,type=Path,required=True)
    p.add_argument("--threads",type=int,default=2)
    p.add_argument("--generation",choices=("v2","v4"),default="v2")
    p.add_argument("--preview-root",type=Path,help="Explicit existing directory for temporary model graphs")
    p.add_argument("--parent-pid",type=int)
    a=p.parse_args()
    if a.parent_pid is not None:
        if a.parent_pid<=1 or os.getppid()!=a.parent_pid:
            p.error("Managed Scylla owner unavailable")
        def watch_owner():
            while os.getppid()==a.parent_pid:
                time.sleep(.5)
            # Let the main thread handle SIGTERM and remove temporary graphs.
            os.kill(os.getpid(),signal.SIGTERM)
        threading.Thread(target=watch_owner,daemon=True).start()

    os.umask(0o077)
    parent=a.socket.parent
    if not parent.is_dir() or parent.is_symlink() or parent.stat().st_uid!=os.getuid() or parent.stat().st_mode&0o077:
        raise SystemExit("Private owner-only runtime directory required")
    if a.socket.exists() or a.socket.is_symlink():raise SystemExit("Socket already exists; refusing overwrite")
    with tempfile.TemporaryDirectory(prefix="scylla-preview-",dir=a.preview_root or parent) as tmp:
        with ScyllaEngine(a.bundle,a.library,a.design_dir,Path(tmp)/"model",threads=a.threads,generation=a.generation) as engine:
            with Server(str(a.socket),ScyllaHandler) as server:
                server.engine=engine
                os.chmod(a.socket,0o600)
                print("SOUND_SCYLLA_WORKER_READY",flush=True)
                def stop(_signum,_frame):
                    raise KeyboardInterrupt
                signal.signal(signal.SIGTERM,stop)
                try:server.serve_forever()
                except KeyboardInterrupt:pass
                finally:a.socket.unlink(missing_ok=True)


if __name__=="__main__":main()
