"""Real native codec worker acceptance, using the pinned qualification assets."""
import io
import os
from pathlib import Path
import sys
import wave
import struct

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/"tools"))
from tts_worker import Engine, speech_options
from native_codec_cpp import normalize_wav

root=Path(sys.argv[1]).resolve()
device=sys.argv[2]
binary=root/device/f"codec-v0.1.0-bin-linux-x64-{device}"/"bin"/"tts-server"
model=root/"models"
engine=Engine("reader", model, "cpu", codec_server=binary,
              codec_backbone=model/"Soprano-1.1-80M.Q8_0.gguf",
              codec_model=model/"codec-Q8_0.gguf", codec_device=device)
assert engine.supports("codec_cpp")
assert not Engine("reader",model).supports("codec_cpp")
assert not Engine("chatterbox",model,codec_server=binary,codec_backbone=model,codec_model=model).supports("codec_cpp")
def audio(text, opts=None):
    data=engine.synthesize("codec_cpp","default",text,opts)
    with wave.open(io.BytesIO(data)) as f:
        assert f.getframerate()==24000 and f.getsampwidth()==2 and f.getnchannels()==1
        assert 12000<f.getnframes()<24000*30
        assert any(f.readframes(f.getnframes()))
    return data
try:
    engine.retention.acquire("codec_cpp","test",0)
    first=audio("The birch canoe slid on the smooth planks.", {"seed":42})
    worker=engine.models["codec_cpp"]
    pid=worker.child.pid
    assert audio("The birch canoe slid on the smooth planks.", {"seed":42})==first
    assert audio("Hello from Live Latent Lab Sound.", {"seed":42})!=first
    assert engine.models["codec_cpp"].child.pid==pid
    for bad in ({"seed":-2},{"temperature":99},{"unsupported":1}):
        try: speech_options("codec_cpp",bad)
        except ValueError: pass
        else: raise AssertionError("Invalid option accepted")
    try: engine.synthesize("codec_cpp","other","Hello")
    except ValueError: pass
    else: raise AssertionError("Unsupported voice accepted")
    for malformed in (first[:-1],b"",b"RIFF"+b"\xff"*4+b"WAVEfmt "+b"\0"*28):
        try:normalize_wav(malformed)
        except RuntimeError:pass
        else:raise AssertionError("Invalid WAV accepted")
    # Dead backend must fail rather than replay or silently fall back. A new
    # request should start a fresh child and return genuine audio.
    worker.child.kill();worker.child.wait()
    try:audio("Recovery test.", {"seed":42})
    except RuntimeError:pass
    else:raise AssertionError("Dead child accepted")
    assert "codec_cpp" not in engine.models
    audio("Recovery test.", {"seed":42})
    worker=engine.models["codec_cpp"]
    assert worker.child.pid!=pid
    engine.retention.release("codec_cpp","test")
    engine.sweep()
    assert "codec_cpp" not in engine.models and worker.child.poll() is not None
    print("CODEC_CPP_WORKER_PASS",device,"resident=1 crash_recovery=1 eviction=1",flush=True)
finally:
    for worker in engine.models.values(): worker.close()
