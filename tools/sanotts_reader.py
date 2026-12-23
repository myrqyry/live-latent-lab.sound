"""Local sanoTTS voices for the managed reader; no model fetching or fallback."""
import ctypes as C
import hashlib
import importlib.util
import math
import select
from pathlib import Path

VOICES = {
    "en-hfc-26k": "en-hfc-26k",
    "hfc-nano": "en-hfc-nano",
    "heart-nano": "heartnano-f16",
    "heart": "heart-dsp",
}
# Verified publisher revision: 7c78916f93f05b7c2252dd540a5354d0d96fcfa5.
# Pin metadata as well as weights; it names the files upstream opens.
VOICE_FILES = {
    "en-hfc-26k": {
        "meta.json": (706, "a1e6b52b23794cf9ae6f4abcc2de5a0e1cb82fc7acb14307af10685ae498d970"),
        "piper-phoneme-config.json": (6385, "8c7ed7408e7a37602ad6aff4785f44ecb69616b0153ec6a23e920713eba51fac"),
        "tiny_f16.bin": (53254, "66976709c89539ae4420beb34b613943cee1fdfbfddc1deb7b7376daa3977b4e"),
    },
    "en-hfc-nano": {
        "dsp_decoder.npz": (104164, "0a381ef4e994129b1b6fa0ed931975baef8233099254bcda95d2a6921a47331d"),
        "front_q8.bin": (99216, "d38dba8a54e9b8d28c7eaeeded594dab41862beb1e0355d1c50c3f915539e247"),
        "meta.json": (1077, "00ed3de71e0b39f768cbfb98c880a21e8570934cb9e458cfb73ad2f5ae0bd7fc"),
        "nano_q8_meta.h": (6374, "c5e6e753acafd59c1524deed77938ad44edad7e51766a0c176af81908cccf07b"),
        "piper-phoneme-config.json": (3908, "4cb667204839513e03949dbd25e64192cf02573d0f585eb4fee5aa9bbac91a70"),
    },
    "heart-dsp": {
        "dsp_decoder.npz": (160132, "9d7d1429300bb66e7168812d2d49f48b48174eece03d486ac89a9649c00d29d4"),
        "front_f32.bin": (3273696, "02e8086ebedf70216efa7beae274351d7ee916579277e83161748a08325d0b49"),
        "meta.json": (970, "dff025a089d22f5b11391805d058a17987c7b405b22cb5c6864a57952b361ba8"),
        "nano_q8_meta.h": (7324, "989e7192a133b808bcbfb8a34b26a4d6be8ed953a5a9761ad134d060438ae867"),
    },
    "heartnano-f16": {
        "dsp_decoder.npz": (104164, "2e760754ccbef54bd768aa38ec3ee5afe8175d86d234a8def58e9c71623e8459"),
        "front_q8.bin": (75504, "a8681189df2e8299800c56179b66d8c274cc6756cee2114492ef9b6898354acb"),
        "meta.json": (1180, "e15e0dd8bc4d0753d1a4118a270dd605fc2eadcae77afca0eb03f3a38d8c47b4"),
        "nano_q8_meta.h": (6366, "fb6298b5d2cb595139151796374e32d87532f05f6b7340d942f2d963e68d5692"),
    },
}
LIBRARY = Path(__file__).with_name("libsound-sanotts-tiny.so")
RATE = 24000
MAX_SAMPLES = 60 * RATE
PCM_CALLBACK = C.CFUNCTYPE(C.c_int, C.POINTER(C.c_float), C.c_int, C.c_void_p)


def available():
    return LIBRARY.is_file() and importlib.util.find_spec("sanotts") is not None


def disconnected(caller):
    # Reader accepts one request per connection. Readability after the
    # request has been consumed means EOF or an unsupported second request.
    return caller is not None and bool(select.select([caller], [], [], 0)[0])


class Voice:
    def __init__(self, assets, voice):
        if voice not in VOICES:
            raise ValueError("Unknown sanoTTS voice")
        from sanotts.voicepack import load_voice
        directory = Path(assets) / "sanotts" / VOICES[voice]
        for name, (size, digest) in VOICE_FILES[VOICES[voice]].items():
            file = directory / name
            if not file.is_file() or file.stat().st_size != size:
                raise ValueError("Missing or incompatible sanoTTS voice asset")
            if hashlib.sha256(file.read_bytes()).hexdigest() != digest:
                raise ValueError("sanoTTS voice checksum mismatch")
        self.voice = voice
        if voice == "en-hfc-26k":
            pack = load_voice(voice, voice_dir=directory)
            if pack.meta.get("key") != voice or pack.sample_rate != RATE:
                raise ValueError("Mismatched sanoTTS voice package")
            from sanotts.piper_front import PiperFront, require_piper
            if pack.meta.get("runtime") != "tiny":
                raise ValueError("Expected tiny voice")
            require_piper()
            self.frontend = PiperFront(directory / "piper-phoneme-config.json")
            self.blob = pack.model
            self.library = C.CDLL(str(LIBRARY))
            self.infer = self.library.sound_sanotts_tiny
            self.infer.argtypes = [C.c_void_p, C.c_size_t, C.POINTER(C.c_int32),
                                   C.c_int, C.c_float, C.c_int, PCM_CALLBACK, C.c_void_p]
            self.infer.restype = C.c_int
        else:
            from sanotts import Synthesizer
            self.engine = Synthesizer(voice, voice_dir=directory)
            if self.engine.pack.meta.get("key") != voice or self.engine.sample_rate != RATE:
                raise ValueError("Mismatched sanoTTS voice package")

    def synthesize(self, text, length_scale, caller=None):
        import numpy as np
        if (type(length_scale) not in (float, int) or not math.isfinite(length_scale)
                or not .5 <= length_scale <= 2.):
            raise ValueError("Invalid sanoTTS length scale")
        if not text.strip() or "\x00" in text or len(text.encode()) > 600:
            raise ValueError("Invalid sanoTTS text")
        if disconnected(caller):
            raise BrokenPipeError("Speech caller disconnected")
        frames = []
        total = 0

        def append(piece):
            nonlocal total
            if disconnected(caller):
                raise BrokenPipeError("Speech caller disconnected")
            piece = np.asarray(piece, dtype=np.float32).reshape(-1)
            if (not 0 < piece.size <= MAX_SAMPLES - total
                    or not np.isfinite(piece).all()):
                raise ValueError("Invalid or excessive sanoTTS output")
            frames.append(piece.copy())
            total += piece.size

        if self.voice == "en-hfc-26k":
            for sentence in self.frontend.sentences(text):
                if len(sentence) > 1024:
                    raise ValueError("Too many phoneme IDs")
                ids = (C.c_int32 * len(sentence))(*sentence)
                failure = []

                @PCM_CALLBACK
                def emit(pcm, size, _):
                    try:
                        append(np.ctypeslib.as_array(pcm, shape=(size,)))
                        return 0
                    except Exception as exc:
                        failure.append(exc)
                        return 1

                rc = self.infer(self.blob, len(self.blob), ids, len(ids),
                                length_scale, min(5625, (MAX_SAMPLES-total)//256+1),
                                emit, None)
                if failure:
                    raise failure[0]
                if rc:
                    raise ValueError(f"Native sanoTTS failed ({rc})")
        else:
            pieces = self.engine.synthesize_stream(text, duration_length_scale=length_scale)
            try:
                for piece in pieces:
                    append(piece)
            finally:
                pieces.close()
        if not frames:
            raise ValueError("Empty sanoTTS synthesis")
        return np.concatenate(frames), RATE


class VoiceBank:
    """At most four explicitly qualified voices, shared across OBS sources."""
    def __init__(self, assets):
        self.assets = assets
        self.voices = {}

    def synthesize(self, voice, text, length_scale, caller=None):
        if voice not in VOICES:
            raise ValueError("Unknown sanoTTS voice")
        if disconnected(caller):
            raise BrokenPipeError("Speech caller disconnected")
        if voice not in self.voices:
            self.voices[voice] = Voice(self.assets, voice)
        return self.voices[voice].synthesize(text, length_scale, caller)
