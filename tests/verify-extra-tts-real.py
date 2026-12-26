#!/usr/bin/env python3
"""Opt-in real model check; use the staged or installed reader interpreter."""
import io, pathlib, socket, sys, time, wave
import numpy as np
if len(sys.argv)!=4:raise SystemExit('usage: verify-extra-tts-real.py WORKER_DIR PACK_DIR MODEL_ROOT')
sys.path.insert(0,sys.argv[1])
from tts_worker import Engine
from extra_tts import KITTEN_VOICES,MOSS_VOICES
pack,assets=map(pathlib.Path,sys.argv[2:])
e=Engine('reader',assets,'cpu',extra_pack=pack)
for name,voices in [('moss',MOSS_VOICES),('kitten2',KITTEN_VOICES)]:
    assert e.supports(name)
    for voice in voices:
        t=time.monotonic()
        data=e.synthesize(name,voice,'This is my local voice.',{'seed':42})
        with wave.open(io.BytesIO(data)) as f:
            assert f.getnchannels()==1 and f.getsampwidth()==2
            assert f.getframerate()==(24000 if name=='kitten2' else 48000)
            pcm=np.frombuffer(f.readframes(f.getnframes()),dtype='<i2')
            assert len(pcm)>f.getframerate()*.5 and np.count_nonzero(pcm)>1000 and np.std(pcm)>5
            print('SOUND_EXTRA_REAL',name,voice,'frames',len(pcm),'wall',round(time.monotonic()-t,2),'pass=1',flush=True)
    # A caller that has already disconnected must not start generation.
    a,b=socket.socketpair();b.close()
    try:
        try:e.synthesize_for_connection(name,voices[0],'Cancelled.',{'seed':42},a)
        except BrokenPipeError:pass
        else:raise AssertionError('Disconnected caller was accepted')
    finally:a.close()
    e.retention.used(name,0);e.sweep()
    assert name not in e.models
print('SOUND_EXTRA_CATALOG_PASS=1',flush=True)
