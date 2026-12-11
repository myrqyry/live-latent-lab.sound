"""Zyphra native resident Zonos3; the Sound reader owns the only child."""
import http.client
import json
import math
import os
from pathlib import Path
import struct
import sys
import time

from native_codec_cpp import ResidentServer, ZonosWorker, normalize_wav

# Conservative bounds from the release's UI calibration. No waveform effects.
STEERING = {
    'valence': (0., -4., 4.), 'arousal': (0., -4., 4.),
    'projection': (0., -1.5, 2.), 'pitch': (0., -2., 2.),
    'intonation': (0., -2., 2.), 'softness': (0., 0., 4.),
    'liveliness': (0., -4., 4.),
}
DIRECTIONS = {'valence':'mood.valence','arousal':'mood.arousal',
              'pitch':'pitch.pitch','intonation':'pitch.pitch_range',
              'softness':'texture.soft','liveliness':'expressive.expressive'}
PHRASE_CONTROLS = {
    'whisper': {'delivery.whisper':1.5},
    'emphasis': {'emphasis_nv_nodur.emphasis':4.,'mood.arousal':1.},
    'excited': {'mood.valence':2.,'mood.arousal':2.},
    'calm': {'mood.arousal':-2.},
}
LANG_ALIASES = {'auto':'en_us','en':'en_us','fr':'fr_fr','pt':'pt_br','zh':'cmn'}
LANGUAGES = ('en_us','en_gb','fr_fr','de','es','it','pt_br','ja','cmn','ko',
             'ar','bn','bg','cs','da','nl','fi','ka','el','gu','he','hi','hu',
             'id','kn','ms','ml','mr','no','or','pl','pa','ro','ru','sk','sv',
             'tl','ta','te','th','tr','uk','ur','vi')


class NativeZonosWorker(ResidentServer):
    max_audio = 3_600_000
    reference = staticmethod(ZonosWorker.reference)

    def __init__(self, binary, root):
        self.prepare()
        if sys.platform != 'linux':raise ValueError('Unsupported local runtime')
        binary,root=(Path(p).resolve(strict=True) for p in (binary,root))
        backbone,decoder,encoder,steer=(root/name for name in
            ('backbone-ptq.gguf','zac-keep2.gguf','spk-encoder.gguf','steer.gguf'))
        if not binary.is_file() or not os.access(binary,os.X_OK) or not all(p.is_file() for p in (backbone,decoder,encoder,steer)) or not (root/'voices').is_dir():
            raise ValueError('Native Zonos server, matching GGUF assets and voices required')
        env={k:v for k,v in os.environ.items() if not k.startswith(('LLAMA_ARG_','ZONOS3_')) and k not in ('LD_PRELOAD','LD_AUDIT','LD_LIBRARY_PATH')}
        packaged=(binary.parent/'notices'/'EULA-cuda.txt').is_file()
        if packaged and not all((binary.parent/name).is_file() for name in ('libcudart.so.12','libcublas.so.12','libcublasLt.so.12')):
            raise ValueError('Packaged Zonos CUDA runtime incomplete')
        # Legacy developer binaries retain their original toolkit search path.
        env.update(LD_LIBRARY_PATH=str(binary.parent)+('' if packaged else ':/usr/local/cuda/lib64'),HF_HUB_OFFLINE='1',ZONOS3_ACCESS_TOKEN=self.key)
        args=[str(binary),str(backbone),'--zac',str(decoder),'--spk-encoder',str(encoder),'--steer',str(steer),
              '--gpu','--host','127.0.0.1','--port',str(self.port),'--batch','1','--zac-threads','1','--max','480',
              '--tts-default-voices-dir',str(root/'voices')]
        try:
            self.launch(args,env)
            deadline=time.monotonic()+30
            while time.monotonic()<deadline:
                if self.child.poll() is not None:raise RuntimeError('Native Zonos process exited')
                try:
                    capabilities=json.loads(self._request('/v2/capabilities',timeout=.5))
                    if self.gpu_seen.is_set():break
                except (OSError,RuntimeError,ValueError):pass
                time.sleep(.05)
            else:raise RuntimeError('Native Zonos CUDA readiness failed')
            controls=json.loads(self._request('/v2/controls',timeout=2))
            expected=set(DIRECTIONS.values())|{'delivery.whisper','delivery.loud'}|{k for style in PHRASE_CONTROLS.values() for k in style}
            speakers=json.loads(self._request('/v2/speakers',timeout=2))['speakers']
            ids={Path(v['original_name']).stem:v['id'] for v in speakers if v.get('is_default') and set(v.get('speaker_modes',[]))>= {'reference','embedding'}}
            if len(ids)!=27 or 'Savannah_en-American_F_1' not in ids or not expected<=set(controls['directions']) or not set(LANGUAGES)<=set(capabilities['text_norm_languages']):
                raise RuntimeError('Native Zonos capability mismatch')
            self.voices=ids
            print('SOUND_ZONOS3_NATIVE_READY',flush=True)
        except Exception:
            self.close();raise

    def _drain(self):
        for line in iter(lambda:self.child.stdout.readline(4096),b''):
            if b'zonos3: backend = CUDA0' in line:self.gpu_seen.set()

    def payload(self,voice,text,options):
        if voice not in self.voices or not isinstance(text,str) or not text.strip() or '\x00' in text or len(text.encode())>160:
            raise ValueError('Invalid Zonos voice or text')
        opts=dict(options);ref=self.reference(opts.pop('reference_path'));lang=opts.pop('language')
        body={'text':text,'max_tokens':480,'temperature':opts.pop('temperature'),
              'language':LANG_ALIASES.get(lang,lang),'speaker_mode':'embedding' if ref else 'reference'}
        seed=opts.pop('seed');body['seed']=None if seed<0 else seed
        speed,loudness=opts.pop('speed'),opts.pop('loudness');conditions={}
        if speed!=1:conditions['speaking_rate']=15*speed
        if loudness!=0:conditions['loudness']=loudness
        if conditions:body['condition_values']=conditions
        controls={direction:opts[name] for name,direction in DIRECTIONS.items() if opts[name]!=0}
        projection=opts['projection']
        if projection:controls['delivery.whisper' if projection<0 else 'delivery.loud']=abs(projection)
        # These directions modify the actual speaker embedding, so the
        # reference-code prompt cannot represent them. Other controls keep
        # the original preset reference mode.
        if any(opts[k]!=0 for k in ('pitch','intonation','softness')):body['speaker_mode']='embedding'
        if controls:body['controls']=controls
        spans=opts.pop('phrase_spans',[]);style=opts.pop('phrase_style','none')
        if spans:
            if style not in PHRASE_CONTROLS or any(span['end']>len(text) for span in spans):raise ValueError('Phrase span outside text')
            body['control_spans']=[{**span,'controls':PHRASE_CONTROLS[style]} for span in spans]

        if ref:body['speaker_audio_base64']=ref
        else:body['speaker_embedding_id']=self.voices[voice]
        return body

    def synthesize(self,voice,text,options):
        body=self.payload(voice,text,options)
        return normalize_wav(self._request('/v2/generate',{**body,'format':'wav','stream':False},timeout=35),44100,self.max_audio)

    def stream(self,voice,text,options):
        body=self.payload(voice,text,options)
        if self.child is None or self.child.poll() is not None:raise RuntimeError('Native Zonos process unavailable')
        conn=http.client.HTTPConnection('127.0.0.1',self.port,timeout=35)
        try:
            conn.request('POST','/v2/generate',json.dumps({**body,'format':'pcm','stream':True}),
                         {'Authorization':'Bearer '+self.key,'Content-Type':'application/json'})
            response=conn.getresponse()
            if (response.status!=200 or not response.chunked or response.getheader('Content-Type')!='audio/pcm'
                or response.getheader('X-Audio-Sample-Rate')!='44100' or response.getheader('X-Audio-Channels')!='1'
                or response.getheader('X-Audio-Format')!='float32'):
                raise RuntimeError('Invalid native Zonos stream response')
            total=0;carry=b'';audible=False;deadline=time.monotonic()+35
            while True:
                block=response.read1(32768)
                if not block:break
                total+=len(block)
                if total>44100*4*40 or time.monotonic()>deadline:raise RuntimeError('Native Zonos stream exceeded bound')
                block=carry+block;end=len(block)&~3;carry=block[end:];block=block[:end]
                samples=[]
                for (v,) in struct.iter_unpack('<f',block):
                    if not math.isfinite(v):raise RuntimeError('Invalid native Zonos sample')
                    samples.append(round(max(-1.,min(1.,v))*32767))
                if samples:
                    audible=audible or any(samples)
                    yield struct.pack('<%dh'%len(samples),*samples)
            if carry or not total or not audible:raise RuntimeError('Invalid or silent native Zonos stream')
        except (OSError,http.client.HTTPException) as exc:raise RuntimeError('Native Zonos streaming transport failed') from exc
        finally:conn.close()
