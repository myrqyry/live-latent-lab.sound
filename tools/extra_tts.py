"""Optional qualified local Kitten 2 and MOSS Nano engines.

No model acquisition, user-started service, network, or fallback. The native
Kitten command is a cancellable child, MOSS reuses CPU ONNX sessions in the
reader. Both accept only the explicitly provisioned model assets.
"""
import hashlib
import json
import os
from pathlib import Path
import select
import subprocess
import sys
import tempfile
import time

KITTEN_VOICES = ('Bruno','Bella','Jasper','Luna','Rosie','Hugo','Kiki','Leo')
MOSS_VOICES = ('Ava','Bella','Adam','Nathan')
MAX_CHARS = 128
MAX_FRAMES = 180

def check_caller(caller, deadline):
    if caller is not None and select.select([caller],[],[],0)[0]:
        raise BrokenPipeError('Speech caller disconnected')
    if time.monotonic() >= deadline:
        raise TimeoutError('Local speech deadline')

def identity(p):
    s=p.stat()
    return s.st_dev,s.st_ino,s.st_size,s.st_mtime_ns,s.st_ctime_ns

class QualifiedAssets:
    def __init__(self, root, pack, engine):
        self.root=Path(root).resolve(strict=True)
        self.pins=json.loads((Path(pack)/'model-pins.json').read_text())[engine]
        self.checked={}
    def verify(self, caller, deadline):
        for relative,pin in self.pins.items():
            path=self.root/relative
            before=identity(path)
            if not path.is_file() or before[2]!=pin['size']:
                raise ValueError('Missing or incompatible local speech model')
            if self.checked.get(relative)==before:continue
            digest=hashlib.sha256()
            with path.open('rb') as f:
                while block:=f.read(1024*1024):
                    check_caller(caller,deadline)
                    digest.update(block)
            if digest.hexdigest()!=pin['sha256'] or identity(path)!=before:
                raise ValueError('Unqualified local speech artifact')
            self.checked[relative]=before

def configured(pack, assets, engine):
    if pack is None:return False
    p=Path(pack); a=Path(assets)
    if not (p/'model-pins.json').is_file():return False
    if engine=='kitten2':
        return (p/'kitten/bin/kitten-tts').is_file() and (a/'kitten2/config.json').is_file()
    if engine=='moss':
        return (p/'moss/ort_cpu_runtime.py').is_file() and (p/'moss/python/sentencepiece/__init__.py').is_file() and (a/'moss/MOSS-TTS-Nano-100M-ONNX/browser_poc_manifest.json').is_file()
    return False

def validate(engine,voice,text):
    if voice not in (KITTEN_VOICES if engine=='kitten2' else MOSS_VOICES):
        raise ValueError('Unknown local voice')
    if not isinstance(text,str) or not text.strip() or '\x00' in text or len(text.encode())>MAX_CHARS:
        raise ValueError('Local speech chunk must be 1–128 UTF-8 bytes')

class Kitten:
    def __init__(self,assets,pack):
        self.pack=Path(pack).resolve(strict=True);self.assets=QualifiedAssets(Path(assets)/'kitten2',pack,'kitten2')
    def synthesize(self,voice,text,options,caller=None):
        validate('kitten2',voice,text)
        deadline=time.monotonic()+40
        self.assets.verify(caller,deadline)
        check_caller(caller,deadline)
        import numpy as np
        import soundfile as sf
        with tempfile.TemporaryDirectory(prefix='sound-kitten-') as d:
            root=Path(d); wav=root/'speech.wav'; report=root/'report.json'; source=root/'text.txt'
            # The patched, pinned native CLI reads the private file, so a
            # microphone transcript never becomes a process argument.
            source.write_text(text,encoding='utf-8')
            env=os.environ.copy()
            env.pop('HF_TOKEN',None);env.pop('HF_ENDPOINT',None)
            env['HF_HUB_OFFLINE']='1';env['TRANSFORMERS_OFFLINE']='1'
            env['LD_LIBRARY_PATH']=str(self.pack/'kitten/bin')
            cmd=[str(self.pack/'kitten/bin/kitten-tts'),'--offline','--assets',str(self.assets.root),
                 '--data',str(self.pack/'kitten/data'),'--decoder','student_w4','--voice',voice,
                 '--preset',options['preset'],'--seed',str(options['seed']),'--threads','4','--decoder-threads','4',
                 '--max-tokens','256','--text-file',str(source),'--output',str(wav),'--report',str(report)]
            proc=subprocess.Popen(cmd,stdin=subprocess.DEVNULL,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,env=env)
            try:
                while proc.poll() is None:
                    check_caller(caller,deadline)
                    time.sleep(.05)
                check_caller(caller,deadline)
                if proc.returncode or not wav.is_file() or not report.is_file():
                    raise RuntimeError('Kitten local synthesis failed')
                if wav.stat().st_size>24_000*90*4+4096 or report.stat().st_size>512*1024:
                    raise ValueError('Oversized Kitten result')
                stats=json.loads(report.read_text())
                n=stats.get('generated_tokens')
                if type(n) is not int or not 0<n<256:raise RuntimeError('Kitten generation hit token bound')
                samples,rate=sf.read(str(wav),dtype='float32',always_2d=True)
                if rate!=24000 or samples.shape[1]!=1 or not np.isfinite(samples).all():
                    raise ValueError('Invalid Kitten PCM')
                return samples[:,0],rate
            finally:
                if proc.poll() is None:
                    proc.terminate()
                    try:proc.wait(timeout=1)
                    except subprocess.TimeoutExpired:proc.kill();proc.wait()

class Moss:
    def __init__(self,assets,pack):
        self.pack=Path(pack).resolve(strict=True);self.assets=QualifiedAssets(Path(assets)/'moss',pack,'moss')
        self.runtime=None;self.tokenizer=None
    def synthesize(self,voice,text,options,caller=None):
        validate('moss',voice,text)
        deadline=time.monotonic()+40
        before=dict(self.assets.checked)
        self.assets.verify(caller,deadline)
        if self.runtime is None or before!=self.assets.checked:
            import importlib.util
            from importlib import import_module
            runtime_path=self.pack/'moss/ort_cpu_runtime.py'
            # Builder supplied the pinned upstream code, never import code
            # from the model directory. SentencePiece comes from the pack.
            sys.path.insert(0,str(self.pack/'moss/python'))
            try:spm=import_module('sentencepiece')
            finally:sys.path.pop(0)
            spec=importlib.util.spec_from_file_location('_sound_moss_runtime',runtime_path)
            module=importlib.util.module_from_spec(spec);sys.modules[spec.name]=module
            spec.loader.exec_module(module)
            runtime=module.OrtCpuRuntime(self.assets.root,thread_count=4,max_new_frames=MAX_FRAMES,sample_mode='fixed',execution_provider='cpu')
            check_caller(caller,deadline)
            tokenizer=spm.SentencePieceProcessor(model_file=str(runtime.resolve_manifest_relative_path(runtime.manifest['model_files']['tokenizer_model'])))
            self.runtime,self.tokenizer=runtime,tokenizer
        import numpy as np
        r=self.runtime
        r.rng=np.random.default_rng(options['seed'])
        preset=next((v for v in r.manifest['builtin_voices'] if v['voice']==voice),None)
        if preset is None:raise ValueError('Missing MOSS conditioning')
        tokens=self.tokenizer.encode(text,out_type=int)
        if not 0<len(tokens)<=75:raise ValueError('MOSS text token limit exceeded')
        rows=r.build_voice_clone_request_rows(preset['prompt_audio_codes'],tokens)
        check_caller(caller,deadline)
        frames=r.generate_audio_frames(rows,on_frame=lambda *_:check_caller(caller,deadline))
        if not frames or len(frames)>=MAX_FRAMES:raise RuntimeError('MOSS generation hit frame bound')
        channels,length=r.decode_full_audio(frames)
        check_caller(caller,deadline)
        rate=int(r.codec_meta['codec_config']['sample_rate'])
        if rate!=48000 or len(channels)!=2 or not 0<length<=90*rate:
            raise ValueError('Invalid MOSS PCM geometry')
        data=np.asarray(channels,dtype=np.float32)
        if data.shape!=(2,length) or not np.isfinite(data).all():raise ValueError('Invalid MOSS PCM')
        return data.mean(axis=0,dtype=np.float32),rate
