#!/usr/bin/env python3
"""Real packaged model qualification; arguments are worker and model directories."""
import io
import pathlib
import shutil
import socket
import sys
import tempfile
import wave
from unittest.mock import patch
import numpy as np

sys.path.insert(0, sys.argv[1])
from sanotts_reader import Voice, VOICES
from tts_worker import Engine, speech_options

assets = pathlib.Path(sys.argv[2])
text = "A red lantern shines near the lake."
def expect_failure(fn, errors):
    try:
        fn()
    except errors:
        return
    raise AssertionError("Unexpected successful request")

with patch("socket.create_connection", side_effect=AssertionError("Network request")):
    engine = Engine("reader", assets, "cpu")
    assert engine.supports("sanotts")
    for voice in VOICES:
        synth = Voice(assets, voice)
        a, rate = synth.synthesize(text, 1.)
        b, _ = synth.synthesize(text, 1.5)
        assert rate == 24000 and a.size > 24000 and np.isfinite(a).all()
        assert np.std(a) > .001 and b.size > a.size
        caller, peer = socket.socketpair()
        peer.close()
        try:
            expect_failure(lambda: synth.synthesize(text, 1., caller), BrokenPipeError)
        finally:
            caller.close()
        wav = engine.synthesize("sanotts", voice, text, {"length_scale": 1.0})
        with wave.open(io.BytesIO(wav)) as out:
            assert out.getframerate() == 24000 and out.getnchannels() == 1
            assert out.getnframes() == a.size
            pcm = np.frombuffer(out.readframes(out.getnframes()), dtype="<i2")
            assert np.count_nonzero(pcm) > 1000
        assert voice in engine.models["sanotts"].voices
        print("SOUND_SANOTTS_REAL", voice, "frames", a.size, "slower", b.size, "pass=1")
    bank = engine.models["sanotts"]
    assert set(bank.voices) == set(VOICES)
    cached = bank.voices["en-hfc-26k"]
    engine.synthesize("sanotts", "en-hfc-26k", text)
    assert bank.voices["en-hfc-26k"] is cached
    expect_failure(lambda: engine.synthesize("sanotts", "../bad", text), ValueError)
    for value in (True, float("nan"), .1, 3.):
        expect_failure(lambda: speech_options("sanotts", {"length_scale": value}), ValueError)
    engine.retention.used("sanotts", 0)
    engine.sweep()
    assert "sanotts" not in engine.models
    with tempfile.TemporaryDirectory() as tmp:
        root = pathlib.Path(tmp)
        expect_failure(lambda: Voice(root, "en-hfc-26k"), ValueError)
        dest = root / "sanotts/en-hfc-26k"
        shutil.copytree(assets / "sanotts/en-hfc-26k", dest)
        target = dest / "tiny_f16.bin"
        corrupt = bytearray(target.read_bytes())
        corrupt[-1] ^= 1
        target.write_bytes(corrupt)
        expect_failure(lambda: Voice(root, "en-hfc-26k"), ValueError)
        shutil.copyfile(assets / "sanotts/en-hfc-26k/tiny_f16.bin", target)
        assert Voice(root, "en-hfc-26k").synthesize(text, 1.)[0].size > 24000
    print("SOUND_SANOTTS_GUARDS retention=1 corruption=1 missing=1 recover=1 cancel=1 pass=1")
