"""Run real DAC/OBS while a separate resident Vulkan Soprano synthesizes.
No installed service changes. Exit with a failure if either path fails.
"""
import argparse
import io
import os
from pathlib import Path
import subprocess
import sys
import time
import wave

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/"tools"))
from native_codec_cpp import Worker

p=argparse.ArgumentParser()
p.add_argument("assets",type=Path)
p.add_argument("probe",type=Path)
p.add_argument("module",type=Path)
p.add_argument("data",type=Path)
p.add_argument("helper",type=Path)
p.add_argument("pcm",type=Path)
p.add_argument("delay",type=int,choices=[360,400])
p.add_argument("--seconds",type=int,default=30,choices=range(5,121))
a=p.parse_args()
root=a.assets.resolve()
runtime=root/"vulkan/codec-v0.1.0-bin-linux-x64-vulkan"
models=root/"models"
worker=Worker(runtime/"bin/tts-server",models/"Soprano-1.1-80M.Q8_0.gguf",models/"codec-Q8_0.gguf","vulkan")
child=None
times=[]
try:
    def synth():
        start=time.monotonic()
        wav=worker.synthesize("default","The local neural audio engines can work together.",{"seed":42,"temperature":.8,"top_p":.95})
        with wave.open(io.BytesIO(wav)) as f:
            assert f.getframerate()==24000 and f.getnframes()>12000 and any(f.readframes(f.getnframes()))
        return (time.monotonic()-start)*1000
    synth()
    child=subprocess.Popen([str(a.probe.resolve()),str(a.module.resolve()),str(a.data.resolve()),str(a.helper.resolve()),
        str(models/"ibm-research--DAC.speech-Q4_K_M.gguf"),str(a.pcm.resolve()),str(a.delay)],
        env={**os.environ,"SOUND_DAC_STRESS_SECONDS":str(a.seconds),"GGML_VK_VISIBLE_DEVICES":"0"})
    deadline=time.monotonic()+a.seconds+80
    while child.poll() is None and time.monotonic()<deadline:
        times.append(synth())
        time.sleep(.03)
    assert child.poll()==0 and len(times)>=a.seconds, f"DAC failed or insufficient concurrent work: {child.poll()}, {len(times)}"
    times.sort()
    print(f"DAC_SOPRANO_CONTENTION_PASS=1 requests={len(times)} tts_median_ms={times[len(times)//2]:.3f} tts_max_ms={times[-1]:.3f}",flush=True)
finally:
    if child and child.poll() is None:child.terminate();child.wait(timeout=10)
    worker.close()
