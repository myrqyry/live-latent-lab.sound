#!/usr/bin/env python3
"""Same-user Unix socket TTS worker; persistent, explicitly selected local engines."""
import argparse
import gc
import math
import ctypes
import time
import io
import json
import os
import socketserver
import signal
import threading
import wave
from http.server import BaseHTTPRequestHandler
from pathlib import Path

MAX_TEXT = 600  # UTF-8 bytes, bound local inference and audio duration
MAX_SECONDS = 90
NATIVE_WORKERS = ("kokoro_native", "chatterbox_native", "codec_cpp", "zonos3", "moshi_native")

# Per-engine native controls. Ranges are qualified application bounds,
# not a claim that every extreme value produces pleasing speech.
OPTIONS = {
    'bark': {'seed': (42, 0, 2147483647), 'temperature': (.7, .1, 1.), 'fine_temperature': (.5, .1, 1.)},
    'scylla': {
        'generation': ('v2','v4'), 'punctuation_pause_ms': (0.,0.,500.),
        'intensity': (0.,-2.,2.), 'pace': (0.,-2.,2.), 'model_pitch': (0.,-2.,2.),
        'auto_intensity': True, 'auto_pace': True, 'auto_pitch': True,
        'mode': ('trained','blend','trio','quartet','recipe'), 'parent_b': 'gwen',
        'parent_c': 'poppy', 'parent_d': 'felix',
        **{axis+suffix: (.5,0.,1.) for axis in ('blend','identity','prosody','vocoder') for suffix in ('_c','_d')},
        'blend': (.5,0.,1.), 'independent': False,
        'identity': (.5,0.,1.), 'prosody': (.5,0.,1.), 'vocoder': (.5,0.,1.),
        'recipe': '', 'design': '', 'language': ('auto','en_us','en_gb','de','es','fr','it','vi'),
        'speed': (1.,.5,2.), 'seed': (5,0,2147483647), 'steps': (4,1,16),
        'style': ('Neutral','Soft','Assertive','Warm','Bright','Lower pitch','Higher pitch','Custom','File'),
        'style_file': '', 'energy': (2.,1.4,2.3), 'tension': (2.,1.,2.4),
        'valence': (2.,1.4,2.2), 'assertiveness': (2.,1.8,2.4),
        'pitch': (0.,-4.,4.), 'weight': (0.,-6.,6.), 'resonance': (0.,-6.,6.), 'air': (0.,-6.,6.),
    },
    'spectral_vocal': {'mode': ('score','lyrics'), 'melody': '', 'speed': (1., .5, 2.), 'approximate_schwa': False},
    'spectral': {'pitch_ratio': (1., .5, 2.), 'speed': (1., .5, 2.), 'approximate_schwa': False},
    'zonos3': {'seed': (42, -1, 2147483647), 'temperature': (.75, .1, 1.5), 'speed': (1., .5, 2.), 'loudness': (0., -40., 0.), 'language': ('auto','en','fr','de','es','it','pt','ja','zh'), 'reference_path': ''},
    'codec_cpp': {'seed': (42, 0, 2147483647), 'temperature': (.8, .1, 1.5), 'top_p': (.95, .05, 1.)},
    'moshi_native': {},
    'kokoro_native': {'speed': (1.0, .5, 2.0), 'seed': (-1, -1, 2147483647), 'text_chunk_size': (240, 16, 240)},
    'chatterbox_native': {
        'temperature': (.8, .1, 1.5), 'top_k': (1000, 0, 6563),
        'top_p': (.95, .05, 1.), 'repetition_penalty': (1.2, .5, 2.),
        'seed': (0, 0, 2147483647), 'max_tokens': (1000, 1, 1000), 'text_chunk_size': (128, 16, 128),
    },
    'kokoro': {
        'speed': (1.0, .5, 2.0), 'language': ('auto', 'en-us', 'en-gb'),
        'is_phonemes': False, 'trim': True, 'sentence_pause': (.25, 0., 2.),
        'clause_pause': (.1, 0., 2.),
    },
    'sanotts': {'length_scale': (1., .5, 2.)},
    'kitten2': {'seed': (42,0,2147483647), 'preset': ('stable','expressive')},
    'moss': {'seed': (42,0,2147483647)},
    'piper': {
        'length_scale': (1., .5, 2.), 'noise_scale': (.667, 0., 2.),
        'noise_w_scale': (.8, 0., 2.), 'normalize_audio': True,
        'volume': (1., .05, 2.),
    },
    'chatterbox': {
        'temperature': (.8, .1, 1.5), 'top_k': (1000, 0, 6563),
        'top_p': (.95, .05, 1.), 'repetition_penalty': (1.2, .5, 2.),
        'audio_prompt_path': '', 'norm_loudness': True,
    },
    'edge': {'rate': (0, -50, 100), 'pitch': (0, -50, 50), 'volume': (0, -90, 100)},
    'tiktok': {},
}

from native_zonos3 import STEERING as ZONOS_STEERING, LANGUAGES as ZONOS_LANGUAGES
OPTIONS['zonos3'].update(ZONOS_STEERING)
OPTIONS['zonos3'].update(phrase_style=('none','whisper','emphasis','excited','calm'),phrase_spans=[])
OPTIONS['zonos3']['language'] += tuple(v for v in ZONOS_LANGUAGES if v not in OPTIONS['zonos3']['language'])

def speech_options(model, raw):
    if model not in OPTIONS or not isinstance(raw, dict):
        raise ValueError('Invalid speech options')
    schema = OPTIONS[model]
    if raw.keys() - schema.keys():
        raise ValueError('Unsupported synthesis option')
    options = {}
    for k, spec in schema.items():
        default = spec[0] if isinstance(spec, tuple) else spec
        v = raw.get(k, default)
        if isinstance(default, bool):
            valid = type(v) is bool
        elif isinstance(default, list):
            valid = isinstance(v,list) and len(v)<=160
            end=0
            if valid:
                for span in v:
                    if not isinstance(span,dict) or set(span)!={'start','end'} or type(span['start']) is not int or type(span['end']) is not int or not end<=span['start']<span['end']<=160:
                        valid=False;break
                    end=span['end']
        elif isinstance(default, str):
            valid = isinstance(v, str) and (v in spec if isinstance(spec, tuple) else len(v.encode()) <= 4096 and '\x00' not in v)
        else:
            valid = type(v) in (int, float) and math.isfinite(v) and spec[1] <= v <= spec[2]
            if isinstance(default, int):
                valid = valid and type(v) is int
        if not valid:
            raise ValueError('Invalid synthesis option: ' + k)
        options[k] = v
    if model=='zonos3' and options['phrase_spans'] and options['phrase_style']=='none':raise ValueError('Phrase delivery required')
    return options

class Retention:
    """One lease per source and model. Only the serial server mutates this."""
    def __init__(self, clock=time.monotonic):
        self.clock = clock
        self.records = {}
        self.anonymous = {}

    @staticmethod
    def deadline(now, ttl):
        return float("inf") if ttl == -1 else now + ttl

    def acquire(self, model, client, ttl):
        rows = self.records.setdefault(model, {})
        self.evictable(model)  # prune expired records before applying the limit
        if client not in rows and len(rows) >= 256:
            raise ValueError("Too many model leases")
        rows[client] = (True, self.clock() + 120, ttl)
        self.anonymous.pop(model, None)

    def release(self, model, client):
        rows = self.records.get(model, {})
        previous = rows.get(client)
        if previous and previous[0]:
            rows[client] = (False, self.deadline(self.clock(), previous[2]), previous[2])

    def used(self, model, ttl):
        # Unmanaged/old clients get a bounded idle cache. Managed requests
        # are additionally protected by their source's independent lease.
        self.evictable(model)
        if not self.records.get(model):
            self.anonymous[model] = self.deadline(self.clock(), ttl)

    def evictable(self, model):
        now = self.clock()
        rows = self.records.get(model, {})
        for client, (active, deadline, ttl) in list(rows.items()):
            if active and now >= deadline:
                # Crashed client: never leave an eternal orphan lease.
                rows[client] = (False, self.deadline(deadline, max(0, ttl)), ttl)
            if not rows[client][0] and now >= rows[client][1]:
                del rows[client]
        if self.anonymous.get(model, 0) <= now:
            self.anonymous.pop(model, None)
        return not rows and model not in self.anonymous

    def status(self, models):
        names = sorted(set(models) | set(self.records))
        return {"loaded": sorted(models), "active": {
            name: sum(row[0] for row in self.records.get(name, {}).values())
            for name in names}}

def load_piper_voice(piper, model_path, device="auto"):
    """Prefer CUDA when ONNX Runtime actually provides it; retain CPU fallback.

    ONNX Runtime can silently replace an unavailable CUDA EP with CPU. Inspect
    the resulting session instead of treating use_cuda=True as proof of GPU.
    """
    import onnxruntime as ort
    if device not in ("auto", "cpu", "cuda"):
        raise ValueError("Unknown reader device")
    cuda_available = "CUDAExecutionProvider" in ort.get_available_providers()
    if device == "cuda" and not cuda_available:
        raise RuntimeError("CUDA execution provider unavailable")
    if cuda_available and device != "cpu":
        try:
            voice = piper.load(model_path, use_cuda=True)
            if "CUDAExecutionProvider" in voice.session.get_providers():
                print("SOUND_TTS_PROVIDER model=piper selected=cuda", flush=True)
                return voice
            if device == "cuda":
                raise RuntimeError("CUDA execution provider not selected")
            print("SOUND_TTS_PROVIDER_FALLBACK model=piper cause=cuda_not_selected", flush=True)
        except Exception as exc:
            if device == "cuda":
                raise
            print("SOUND_TTS_PROVIDER_FALLBACK model=piper cause=" + type(exc).__name__, flush=True)
    voice = piper.load(model_path, use_cuda=False)
    print("SOUND_TTS_PROVIDER model=piper selected=cpu", flush=True)
    return voice


def load_kokoro_voice(kokoro, model_path, voices_path, device="auto"):
    import onnxruntime as ort
    if device not in ("auto", "cpu", "cuda"):
        raise ValueError("Unknown reader device")
    available = ort.get_available_providers()
    cuda = "CUDAExecutionProvider" in available and device != "cpu"
    if device == "cuda" and not cuda:
        raise RuntimeError("CUDA execution provider unavailable")
    if cuda:
        try:
            session = ort.InferenceSession(str(model_path), providers=["CUDAExecutionProvider", "CPUExecutionProvider"])
            if "CUDAExecutionProvider" in session.get_providers():
                voice = kokoro.from_session(session, str(voices_path))
                print("SOUND_TTS_PROVIDER model=kokoro registered=" + ",".join(session.get_providers()), flush=True)
                return voice
            if device == "cuda":
                raise RuntimeError("CUDA execution provider not selected")
            print("SOUND_TTS_PROVIDER_FALLBACK model=kokoro cause=cuda_not_selected", flush=True)
        except Exception as exc:
            if device == "cuda":
                raise
            print("SOUND_TTS_PROVIDER_FALLBACK model=kokoro cause=" + type(exc).__name__, flush=True)
    session = ort.InferenceSession(str(model_path), providers=["CPUExecutionProvider"])
    voice = kokoro.from_session(session, str(voices_path))
    print("SOUND_TTS_PROVIDER model=kokoro registered=" + ",".join(session.get_providers()), flush=True)
    return voice


class Engine:
    def __init__(self, mode, assets, device="auto", native_library=None, native_model=None, turbo_library=None, turbo_model=None,
                 codec_server=None, codec_backbone=None, codec_model=None, codec_device="cpu", zonos_server=None, zonos_backbone=None, zonos_mmproj=None, zonos_native_root=None, moshi_config=None, extra_pack=None):
        self.mode, self.assets = mode, assets
        self.device = device
        self.native_library, self.native_model = native_library, native_model
        self.turbo_library, self.turbo_model = turbo_library, turbo_model
        self.zonos_config = (zonos_server, zonos_backbone, zonos_mmproj)
        self.zonos_native_root = zonos_native_root
        if zonos_native_root and (zonos_backbone or zonos_mmproj):raise ValueError("Mixed Zonos runtime configuration")
        self.codec_config = (codec_server, codec_backbone, codec_model, codec_device)
        self.moshi_config = moshi_config
        self.extra_pack = extra_pack
        self.models = {}
        self.retention = Retention()

    def supports(self, model):
        if self.moshi_config and len(self.moshi_config)==5 and model!='moshi_native':return False
        if model == 'moshi_native':
            return self.mode == 'reader' and bool(self.moshi_config)
        if model == 'zonos3':
            return self.mode == 'reader' and bool(self.zonos_config[0]) and (bool(self.zonos_native_root) or all(self.zonos_config))
        if model == 'codec_cpp':
            return self.mode == 'reader' and all(self.codec_config[:3])
        if model == 'chatterbox_native':
            return self.mode == 'reader' and bool(self.turbo_library and self.turbo_model)
        if model in ('kitten2','moss'):
            if self.mode!='reader' or self.extra_pack is None:return False
            from extra_tts import configured
            return configured(self.extra_pack,self.assets,model)
        if model == 'sanotts':
            if self.mode != 'reader':
                return False
            from sanotts_reader import available
            return available()
        if model == 'kokoro_native':
            return self.mode == 'reader' and bool(self.native_library and self.native_model)
        return model in (('kokoro','piper') if self.mode == 'reader' else ('chatterbox',))

    def close(self):
        for model in NATIVE_WORKERS:
            worker = self.models.pop(model, None)
            if worker is not None:
                try:
                    worker.close()
                except Exception as exc:
                    print('SOUND_TTS_WORKER_CLEANUP_ERROR', model, type(exc).__name__, flush=True)

    def sweep(self):
        # Called only between HTTP requests, never during inference.
        for model in list(set(self.models) | set(self.retention.records)):
            expired = model=='moshi_native' and model in self.models and self.models[model].expired()
            if (self.retention.evictable(model) or expired) and model in self.models:
                if model in NATIVE_WORKERS:
                    self.models[model].close()
                del self.models[model]
                gc.collect()
                if model == 'chatterbox':
                    try:
                        import torch
                        torch.cuda.empty_cache()
                    except Exception as exc:
                        print('SOUND_TTS_CUDA_CLEANUP_ERROR', type(exc).__name__, flush=True)
                # glibc may retain large freed model-loading allocations.
                # Best effort only; imported runtimes and CUDA context stay.
                try:
                    ctypes.CDLL(None).malloc_trim(0)
                except (AttributeError, OSError):
                    pass
                print('SOUND_TTS_MODEL_UNLOADED', model, flush=True)


    def zonos_worker(self):
        if self.zonos_native_root:
            from native_zonos3 import NativeZonosWorker
            return NativeZonosWorker(self.zonos_config[0], self.zonos_native_root)
        from native_codec_cpp import ZonosWorker
        return ZonosWorker(*self.zonos_config)

    def stream(self,model,voice,text,options,caller=None):
        if model=='moshi_native':
            from native_moshi import Worker,validate,check_caller
            if not self.supports(model):raise ValueError('Native Moshi not configured')
            speech_options(model,options)
            validate(voice,text)
            check_caller(caller)
            self.sweep()
            if model not in self.models:self.models[model]=Worker(*self.moshi_config)
            try:yield from self.models[model].stream(voice,text,caller)
            except (RuntimeError,OSError,GeneratorExit):
                self.models.pop(model).close()
                raise
            return
        if model!='zonos3' or not self.supports(model):raise ValueError('Streaming backend not configured')
        if model not in self.models:self.models[model]=self.zonos_worker()
        try:yield from self.models[model].stream(voice,text,speech_options(model,options))
        except (RuntimeError,GeneratorExit):
            self.models.pop(model).close();raise

    def synthesize_for_connection(self, model, voice, text, options, caller):
        if model in ('sanotts','kitten2','moss'):
            return self.synthesize(model, voice, text, options, caller=caller)
        if model != 'moshi_native':
            return self.synthesize(model,voice,text,options)
        from native_moshi import Worker,validate,check_caller
        if not self.supports(model):raise ValueError('Native Moshi not configured')
        speech_options(model,options)
        validate(voice,text)
        check_caller(caller)
        self.sweep()
        if model not in self.models:self.models[model]=Worker(*self.moshi_config)
        try:
            return self.models[model].synthesize(voice,text,caller)
        except (RuntimeError,OSError):
            self.models.pop(model).close()
            raise

    def synthesize(self, model, voice, text, options=None, caller=None):
        if self.moshi_config and len(self.moshi_config)==5 and model!="moshi_native":raise ValueError("Paired reader supports only Moshi")
        options = speech_options(model, {} if options is None else options)
        if model == "moshi_native":return self.synthesize_for_connection(model,voice,text,options,None)
        if model == 'zonos3':
            if not self.supports(model):raise ValueError('Zonos3 not configured')
            if model not in self.models:self.models[model]=self.zonos_worker()
            try:return self.models[model].synthesize(voice,text,options)
            except RuntimeError:
                self.models.pop(model).close();raise
        if model == 'codec_cpp':
            from native_codec_cpp import Worker
            if not self.supports(model):
                raise ValueError('codec.cpp not configured')
            if voice != 'default' or not text.strip() or '\x00' in text or len(text.encode())>160:
                raise ValueError('Invalid Soprano voice or text')
            if model not in self.models:
                self.models[model]=Worker(*self.codec_config)
            try:
                return self.models[model].synthesize(voice,text,options)
            except RuntimeError:
                self.models.pop(model).close()
                raise
        if model == 'chatterbox_native':
            from native_turbo import Worker, validate
            if not self.supports(model):
                raise ValueError('Native Turbo not configured')
            validate(voice, text, options)
            if model not in self.models:
                self.models[model] = Worker(self.turbo_library, self.turbo_model)
            try:
                return self.models[model].synthesize(voice, text, options)
            except RuntimeError:
                self.models.pop(model).close()
                raise
        if model == 'kokoro_native':
            from native_kokoro import Worker, validate
            if not self.supports(model):
                raise ValueError('Native Kokoro not configured')
            validate(voice, text, options['speed'])
            if model not in self.models:
                self.models[model] = Worker(self.native_library, self.native_model)
            try:
                return self.models[model].synthesize(voice, text, options['speed'], options['seed'], options['text_chunk_size'])
            except RuntimeError:
                self.models.pop(model).close()
                raise
        import numpy as np
        if model in ('kitten2','moss'):
            if not self.supports(model):raise ValueError('Qualified optional local TTS runtime or assets unavailable')
            from extra_tts import Kitten,Moss,validate
            validate(model,voice,text)
            if model not in self.models:self.models[model]=(Kitten if model=='kitten2' else Moss)(self.assets,self.extra_pack)
            try:samples,rate=self.models[model].synthesize(voice,text,options,caller)
            except (RuntimeError,OSError,ValueError):
                self.models.pop(model,None);raise
        elif model == 'sanotts':
            from sanotts_reader import VoiceBank
            if not self.supports(model):
                raise ValueError('Packaged sanoTTS runtime unavailable')
            if model not in self.models:
                self.models[model] = VoiceBank(self.assets)
            samples, rate = self.models[model].synthesize(voice, text, options['length_scale'], caller)
        elif model == 'kokoro' and self.mode == 'reader':
            from kokoro_onnx import Kokoro
            if model not in self.models:
                self.models[model] = load_kokoro_voice(Kokoro, self.assets/'kokoro/kokoro-v1.0.fp16.onnx',
                                                       self.assets/'kokoro/voices-v1.0.bin', self.device)
            engine = self.models[model]
            if voice not in engine.get_voices() or voice[:2] not in ('af','am','bf','bm'):
                raise ValueError('Select a supported English Kokoro voice')
            lang = options.pop('language')
            if lang == 'auto':
                lang = 'en-gb' if voice.startswith('b') else 'en-us'
            samples, rate = engine.create(text, voice=voice, lang=lang, **options)
        elif model == 'piper' and self.mode == 'reader':
            from piper import PiperVoice
            if voice != 'en_US-amy-low':
                raise ValueError('Unknown local Piper voice')
            if model not in self.models:
                self.models[model] = load_piper_voice(PiperVoice, self.assets/'piper/en_US-amy-low.onnx', self.device)
            from piper.config import SynthesisConfig
            chunks = list(self.models[model].synthesize(text, SynthesisConfig(**options)))
            if not chunks:
                raise ValueError('Empty Piper result')
            rate = chunks[0].sample_rate
            if any(c.sample_rate != rate or c.sample_channels != 1 or c.sample_width != 2 for c in chunks):
                raise ValueError('Unexpected Piper output format')
            samples = np.frombuffer(b''.join(c.audio_int16_bytes for c in chunks), dtype='<i2').astype(np.float32)/32768
        elif model == 'chatterbox' and self.mode == 'chatterbox':
            from chatterbox.tts_turbo import ChatterboxTurboTTS
            if voice != 'default':
                raise ValueError('Only the cached built-in voice is qualified')
            if model not in self.models:
                self.models[model] = ChatterboxTurboTTS.from_local(self.assets, device='cuda', nano=True)
            engine = self.models[model]
            # Reference conditioning mutates this cached engine. Restore the
            # built-in conditioning even if the request fails, so a different
            # OBS source never inherits the preceding source's reference.
            prompt = options.pop('audio_prompt_path')
            if prompt:
                import soundfile as sf
                path = Path(prompt)
                if (path.suffix.lower() not in ('.wav', '.flac') or not path.is_file()
                        or path.stat().st_size > 32 * 1024 * 1024):
                    raise ValueError('Reference must be a local WAV or FLAC, at most 32 MiB')
                info = sf.info(str(path))
                if not 5.0 < info.duration <= 60.0:
                    raise ValueError('Reference must be longer than 5 and at most 60 seconds')
            default_conds = engine.conds
            try:
                samples, rate = engine.generate(text, audio_prompt_path=prompt or None, **options).detach().cpu().numpy(), engine.sr
            finally:
                engine.conds = default_conds
        else:
            raise ValueError('Unsupported backend')
        samples = np.asarray(samples, dtype=np.float32).reshape(-1)
        if not (8000 <= rate <= 48000 and 0 < samples.size <= rate*MAX_SECONDS
                and np.isfinite(samples).all() and np.abs(samples).max() > .001):
            raise ValueError('Invalid or silent speech result')
        buf = io.BytesIO()
        with wave.open(buf, 'wb') as out:
            out.setnchannels(1)
            out.setsampwidth(2)
            out.setframerate(rate)
            out.writeframes((np.clip(samples, -1, 1)*32767).astype('<i2').tobytes())
        return buf.getvalue()

class Handler(BaseHTTPRequestHandler):
    def setup(self):
        self.request.settimeout(10)
        super().setup()

    def log_message(self, *_):
        pass # no user text in logs

    def reply(self, code, body, mime='application/json'):
        self.send_response(code)
        self.send_header('Content-Type', mime)
        self.send_header('Content-Length', str(len(body)))
        self.send_header('Cache-Control', 'no-store')
        self.send_header('X-Sound-TTS-Options', '1')
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        if self.path == '/healthz':
            self.reply(200, b'{"ok":true}')
        elif self.path == '/v1/models/status' and hasattr(self.server.engine, 'retention'):
            engine = self.server.engine
            engine.sweep()
            self.reply(200, json.dumps(engine.retention.status(engine.models)).encode())
        else:
            self.reply(404, b'{}')

    def do_POST(self):
        try:
            n = int(self.headers.get('Content-Length', '0'))
            if self.path not in ('/v1/audio/speech','/v1/audio/stream','/v1/models/lease') or not 0 < n <= 8192:
                raise ValueError('Invalid request')
            obj = json.loads(self.rfile.read(n))
            engine = self.server.engine
            if self.path == '/v1/models/lease':
                if not hasattr(engine, 'retention'):
                    raise ValueError('No local model leases')
                model, client, action = obj['model'], obj['client'], obj['action']
                ttl = obj.get('ttl', 0)
                if (not engine.supports(model) or not isinstance(client, str) or
                    not 1 <= len(client) <= 128 or type(ttl) is not int or
                    not -1 <= ttl <= 3600 or action not in ('acquire','release')):
                    raise ValueError('Invalid lease')
                if action == 'acquire':
                    engine.retention.acquire(model, client, ttl)
                else:
                    engine.retention.release(model, client)
                engine.sweep()
                self.reply(200, b'{"ok":true}')
                return
            text = obj['input']
            limit = 4096 if obj.get('model') == 'spectral_vocal' else MAX_TEXT
            if not isinstance(text, str) or not text.strip() or len(text.encode()) > limit:
                raise ValueError(f'Text must be 1–{limit} UTF-8 bytes')
            streaming=self.path=='/v1/audio/stream'
            if obj.get('response_format') != ('pcm16' if streaming else 'wav'):
                raise ValueError('Incorrect audio format')
            if streaming and obj.get('model') not in ('zonos3','moshi_native'):raise ValueError('Streaming backend unsupported')
            ttl = obj.get('retention_ttl', 30)
            if type(ttl) is not int or not -1 <= ttl <= 3600:
                raise ValueError('Invalid TTL')
            options = speech_options(obj['model'], obj.get('options', {}))
            if streaming:
                chunks=engine.stream(obj['model'],obj['voice'],text,options,self.connection) if obj['model']=='moshi_native' else engine.stream(obj['model'],obj['voice'],text,options)
                try:
                    first=next(chunks) # validate upstream before committing headers
                    self.protocol_version='HTTP/1.1';self.close_connection=True
                    self.send_response(200)
                    rate=24000 if obj['model']=='moshi_native' else 44100
                    self.send_header('Content-Type',f'audio/pcm;rate={rate};encoding=signed-int;bits=16')
                    self.send_header('Transfer-Encoding','chunked')
                    self.send_header('Connection','close')
                    self.send_header('Cache-Control','no-store')
                    self.send_header('X-Sound-TTS-Options','1')
                    try:
                        self.end_headers()
                        def send(block):
                            self.wfile.write(('%x\r\n'%len(block)).encode()+block+b'\r\n')
                        send(first)
                        for block in chunks:send(block)
                        self.wfile.write(b'0\r\n\r\n')
                    except Exception as exc:
                        # No terminal chunk on failure: downstream must reject incomplete audio.
                        print('SOUND_TTS_STREAM_ERROR',type(exc).__name__,flush=True)
                finally:
                    chunks.close()
                    if engine.supports(obj['model']):engine.retention.used(obj['model'],ttl)
                return
            try:
                # Opt-in disconnect-aware backend; other engines retain their
                # existing synthesis contract.
                if hasattr(engine,'synthesize_for_connection'):
                    audio = engine.synthesize_for_connection(obj['model'],obj['voice'],text,options,self.connection)
                else:
                    audio = engine.synthesize(obj['model'], obj['voice'], text, options)
            finally:
                if hasattr(engine, 'retention') and engine.supports(obj['model']):
                    engine.retention.used(obj['model'], ttl)
            self.reply(200, audio, 'audio/wav')
        except (BrokenPipeError, ConnectionResetError):
            return
        except Exception as exc:
            # No plaintext input or paths in error responses.
            print('SOUND_TTS_ERROR', type(exc).__name__, flush=True)
            try:
                self.reply(400 if isinstance(exc, (ValueError, KeyError, TypeError)) else 503,
                           b'{"error":"Speech generation failed"}')
            except OSError:
                pass

class Server(socketserver.UnixStreamServer):
    request_queue_size = 16
    def service_actions(self):
        if hasattr(self.engine, 'sweep'):
            self.engine.sweep()

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--mode', choices=['reader','chatterbox'], required=True)
    parser.add_argument('--assets', type=Path, required=True)
    parser.add_argument('--socket', type=Path, required=True)
    parser.add_argument('--parent-pid', type=int, help='Managed reader owner process')
    parser.add_argument('--device', choices=['auto','cpu','cuda'], default='auto', help='Reader ONNX provider policy')
    parser.add_argument("--packaged-kokoro-library", type=Path)
    parser.add_argument("--packaged-turbo-library", type=Path)
    parser.add_argument("--native-kokoro-library", type=Path)
    parser.add_argument("--native-kokoro-model", type=Path)
    parser.add_argument("--native-turbo-library", type=Path)
    parser.add_argument("--native-turbo-model", type=Path)
    parser.add_argument("--packaged-codec-server", type=Path)
    parser.add_argument("--codec-cpp-server", type=Path)
    parser.add_argument("--codec-cpp-backbone", type=Path)
    parser.add_argument("--codec-cpp-model", type=Path)
    parser.add_argument("--codec-cpp-device", choices=["cpu","vulkan"], default="cpu")
    parser.add_argument("--packaged-zonos-server", type=Path)
    parser.add_argument("--zonos-server", type=Path)
    parser.add_argument("--zonos-backbone", type=Path)
    parser.add_argument("--zonos-mmproj", type=Path)
    parser.add_argument("--zonos-native-root", type=Path, help="Official native Zonos3 GGUF directory")
    parser.add_argument("--moshi-worker",type=Path)
    parser.add_argument("--moshi-runtime",type=Path)
    parser.add_argument("--moshi-model-root",type=Path)
    parser.add_argument("--moshi-pair-pressure-fd",type=int)
    parser.add_argument("--extra-tts-pack",type=Path)
    args = parser.parse_args()
    if args.extra_tts_pack and (args.mode!="reader" or not (args.extra_tts_pack/"model-pins.json").is_file()):parser.error("Invalid optional local speech pack")
    if args.moshi_worker and args.moshi_runtime and args.moshi_model_root is None:
        # Explicit provision in the managed reader runtime; model root
        # is relative to the selected source's reader assets directory.
        args.moshi_model_root=args.assets/"moshi"
    moshi_paths=(args.moshi_worker,args.moshi_runtime,args.moshi_model_root)
    if any(moshi_paths) and (args.mode!='reader' or not all(moshi_paths)):
        parser.error("Moshi requires reader mode, local worker/runtime and model root (default assets/moshi)")
    if args.moshi_pair_pressure_fd is not None:
        if not all(moshi_paths) or args.parent_pid is None or args.moshi_pair_pressure_fd<3:
            parser.error("Paired Moshi requires an owned managed reader and local runtime")
        try:os.fstat(args.moshi_pair_pressure_fd)
        except OSError:parser.error("Missing paired Moshi reservation")
        quant=args.moshi_model_root/"tts-q4-transformer.gguf"
        if not quant.is_file():parser.error("Missing paired Q4 TTS artifact")
        moshi_paths=(*moshi_paths,quant,args.moshi_pair_pressure_fd)
    if args.packaged_zonos_server:
        if args.mode!="reader" or any((args.zonos_server,args.zonos_backbone,args.zonos_mmproj,args.zonos_native_root)):
            parser.error("Packaged Zonos cannot mix with explicit runtime configuration")
        model_root=args.assets/"zonos3"
        if all((model_root/name).is_file() for name in ("backbone-ptq.gguf","zac-keep2.gguf","spk-encoder.gguf","steer.gguf")) and (model_root/"voices").is_dir():
            args.zonos_server,args.zonos_native_root=args.packaged_zonos_server,model_root
    zonos_paths=(args.zonos_server,args.zonos_backbone,args.zonos_mmproj,args.zonos_native_root)
    if any(zonos_paths):
        native=bool(args.zonos_native_root)
        if args.mode!="reader" or not args.zonos_server or (native and (args.zonos_backbone or args.zonos_mmproj)) or (not native and not (args.zonos_backbone and args.zonos_mmproj)):
            parser.error("Zonos3 requires reader mode and one complete native or existing llama.cpp configuration")
    if args.packaged_codec_server:
        if any((args.codec_cpp_server,args.codec_cpp_backbone,args.codec_cpp_model)) or args.codec_cpp_device!="cpu":
            parser.error("Packaged CPU codec cannot mix with explicit codec configuration")
        backbone=args.assets/"soprano/Soprano-1.1-80M.Q8_0.gguf"
        codec=args.assets/"soprano/codec-Q8_0.gguf"
        if backbone.is_file() and codec.is_file():
            args.codec_cpp_server,args.codec_cpp_backbone,args.codec_cpp_model=args.packaged_codec_server,backbone,codec
    codec_paths=(args.codec_cpp_server,args.codec_cpp_backbone,args.codec_cpp_model)
    if any(codec_paths) and (not all(codec_paths) or args.mode!="reader"):
        parser.error("codec.cpp requires reader mode, server and both GGUF files")
    for kind, path, filename in (
        ("kokoro", args.packaged_kokoro_library, "native-kokoro/kokoro-82m-q8_0.gguf"),
        ("turbo", args.packaged_turbo_library, "native-turbo/chatterbox-turbo-q8_0.gguf"),
    ):
        if path is None:
            continue
        if args.mode != "reader" or getattr(args, "native_"+kind+"_library") or getattr(args, "native_"+kind+"_model"):
            parser.error("Packaged native speech cannot mix with explicit runtime configuration")
        checkpoint = args.assets / filename
        if checkpoint.is_file():
            setattr(args, "native_"+kind+"_library", path)
            setattr(args, "native_"+kind+"_model", checkpoint)
    if bool(args.native_turbo_library) != bool(args.native_turbo_model):
        parser.error("Native Turbo requires both library and model")
    if bool(args.native_kokoro_library) != bool(args.native_kokoro_model):
        parser.error("Native Kokoro requires both library and model")
    if args.parent_pid is not None:
        if args.parent_pid <= 1 or os.getppid() != args.parent_pid:
            parser.error("Managed reader owner is unavailable")
        # Check the process rather than the spawning thread. Linux PDEATHSIG
        # would also fire if the first source's lease thread exited while
        # another source still shared this reader.
        def watch_owner():
            while os.getppid() == args.parent_pid:
                time.sleep(.5)
            os._exit(1)
        threading.Thread(target=watch_owner, daemon=True).start()
    os.environ['HF_HUB_OFFLINE'] = '1'
    os.environ['TRANSFORMERS_OFFLINE'] = '1'
    os.umask(0o077)
    parent = args.socket.parent
    if not parent.is_dir() or parent.is_symlink() or parent.stat().st_uid != os.getuid() or parent.stat().st_mode & 0o077:
        raise SystemExit('Private owner-only runtime directory required')
    if args.socket.exists() or args.socket.is_symlink():
        raise SystemExit('Socket already exists; refusing overwrite')
    args.assets.resolve(strict=True)
    with Server(str(args.socket), Handler) as server:
        server.engine = Engine(args.mode, args.assets, args.device, args.native_kokoro_library, args.native_kokoro_model, args.native_turbo_library, args.native_turbo_model, *codec_paths, args.codec_cpp_device, *zonos_paths, moshi_config=moshi_paths if all(moshi_paths) else None,extra_pack=args.extra_tts_pack)
        os.chmod(args.socket, 0o600)
        def stop_reader(_signum, _frame):
            raise SystemExit(0)
        previous_term = signal.signal(signal.SIGTERM, stop_reader)
        try:
            print('SOUND_TTS_WORKER_READY', args.mode, flush=True)
            server.serve_forever()
        finally:
            try:
                server.engine.close()
            finally:
                args.socket.unlink(missing_ok=True)
                signal.signal(signal.SIGTERM, previous_term)

if __name__ == '__main__':
    main()
