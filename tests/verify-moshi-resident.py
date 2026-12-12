"""Qualification of the private native Moshi session; no OBS or network.
Usage: verify-moshi-resident.py WORKER RELEASE_DIR MODEL_ROOT [OUTPUT_DIR [DERIVED_TTS_GGUF]]
"""
import io
import os
import fcntl
import tempfile
import pathlib
import socket
import subprocess
import sys
import time
import wave
from array import array

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / 'tools'))
from native_kokoro import packet, send

binary, runtime, models = map(lambda p: pathlib.Path(p).resolve(), sys.argv[1:4])
output = pathlib.Path(sys.argv[4]).resolve() if len(sys.argv) >= 5 else None

def reject_before_load(model_root, env, expected):
    parent, child = socket.socketpair()
    try:
        result = subprocess.run([str(binary), str(child.fileno()), str(runtime), str(model_root)],
                                pass_fds=(child.fileno(),), env=env, capture_output=True, timeout=10)
        assert result.returncode != 0 and expected in result.stderr, result.stderr
    finally:
        parent.close()
        child.close()

with tempfile.TemporaryDirectory(prefix='moshi-admission-') as temp:
    env = dict(os.environ, LLL_GPU_INIT_LOCK_DIR=temp)
    reject_before_load(pathlib.Path(temp), env, b'missing model artifact')
    with open(pathlib.Path(temp)/'lll-gpu-init-v1.lock', 'w') as lock:
        os.fchmod(lock.fileno(), 0o600)
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        reject_before_load(models, env, b'GPU initialization unavailable or busy')
    with open(pathlib.Path(temp)/'lll-gpu-audio-pressure-v1.lock', 'w') as lock:
        os.fchmod(lock.fileno(), 0o600)
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        reject_before_load(models, env, b'GPU audio pressure unavailable or busy')
print('MOSHI_ADMISSION_PASS=1', flush=True)

parent, child = socket.socketpair()
parent.settimeout(60)
try:
    proc = subprocess.Popen([str(binary), str(child.fileno()), str(runtime), str(models), *(["--q4-qualification", str(pathlib.Path(sys.argv[5]).resolve())] if len(sys.argv)>5 else [])],
                            pass_fds=(child.fileno(),), stdin=subprocess.DEVNULL)
finally:
    child.close()
try:
    assert packet(parent, 64) == b'READY'
    pid = proc.pid
    outputs = []
    for phrase in ['The quick brown fox jumps over the lazy dog.', 'Hello from Live Latent Lab.', 'The quick brown fox jumps over the lazy dog.']:
        start = time.monotonic()
        send(parent, phrase.encode())
        wav = packet(parent, 24000 * 90 * 2 + 44)
        with wave.open(io.BytesIO(wav)) as audio:
            assert (audio.getframerate(), audio.getnchannels(), audio.getsampwidth()) == (24000, 1, 2)
            samples = array('h', audio.readframes(audio.getnframes()))
            assert samples and max(map(abs, samples)) > 100
            duration = audio.getnframes()/24000
        if output:
            (output / f'resident-{len(outputs)+1}.wav').write_bytes(wav)
        outputs.append(wav)
        assert proc.pid == pid and proc.poll() is None
        print(f'MOSHI_RESIDENT pid={pid} seconds={time.monotonic()-start:.3f} audio={duration:.3f}', flush=True)
    assert outputs[0] != outputs[1]
    assert outputs[0] == outputs[2], "Identical input after intervening utterance changed PCM"
    # Empty request is a terminal protocol violation, not inference.
    parent.sendall(b'\0\0\0\0')
    assert proc.wait(timeout=10) == 1
    print('MOSHI_RESIDENT_PASS=1', flush=True)
finally:
    parent.close()
    if proc.poll() is None:
        proc.terminate()
        try: proc.wait(timeout=2)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait()
