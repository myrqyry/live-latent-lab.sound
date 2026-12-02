#!/usr/bin/env python3
"""Real CPU model and native CLI, including actual speech and synthetic music."""
import argparse
import array
import math
import pathlib
import struct
import subprocess
import sys
import tempfile

p = argparse.ArgumentParser()
p.add_argument("lab", type=pathlib.Path)
p.add_argument("models", type=pathlib.Path)
p.add_argument("speech", type=pathlib.Path)
p.add_argument("--output", type=pathlib.Path)
p.add_argument("--cuda", action="store_true")
p.add_argument("--stream-probe", type=pathlib.Path)
args = p.parse_args()
def run(*a, expect=True):
    r = subprocess.run([str(args.lab), *(["--cuda"] if args.cuda else []), *map(str, a)], capture_output=True, text=True, timeout=90)
    if (r.returncode == 0) != expect:
        raise RuntimeError(r.stdout+r.stderr)
    if expect:
        assert "provider="+("cuda" if args.cuda else "cpu") in r.stdout
        print(r.stdout.strip(), flush=True)
    return r
def pcm(path):
    b = path.read_bytes()
    assert len(b) % 4 == 0
    out = array.array("f")
    out.frombytes(b)
    if sys.byteorder != "little":
        out.byteswap()
    assert all(math.isfinite(x) and abs(x) <= 1.00001 for x in out)
    return out
def error(a, b):
    assert len(a) == len(b)
    return sum((x-y)**2 for x,y in zip(a,b))/len(a)
def power(a):
    return sum(x*x for x in a)/len(a)
def test(root):
    speech, music = root/"speech.f32", root/"music.f32"
    subprocess.run(["ffmpeg", "-nostdin", "-v", "error", "-n", "-i", str(args.speech), "-t", "1.5", "-ar", "44100", "-ac", "1", "-f", "f32le", str(speech)], check=True)
    a = pcm(speech)
    b = array.array("f")
    for i in range(len(a)):
        t = i/44100
        env = math.exp(-4*(t % .375))
        chord = sum(math.sin(2*math.pi*f*t+.1*math.sin(2*math.pi*3*t)) for f in (196,246.94,293.66,392))
        kick = math.exp(-22*(t%.375))*math.sin(2*math.pi*(55*t+2*(1-math.exp(-18*(t%.375)))))
        b.append(.09*env*chord+.08*kick)
    if sys.byteorder != "little":
        b.byteswap()
    music.write_bytes(b.tobytes())
    packed, rec, decoded, low, mr, frozen = [root/x for x in ("speech.sdac44","reconstructed.f32","decoded.f32","coarse.f32","morph.f32","freeze.f32")]
    run("encode", args.models, speech, packed)
    run("reconstruct", args.models, speech, rec, 9)
    run("decode", args.models, packed, decoded, 9)
    run("decode", args.models, packed, low, 2.5)
    run("morph", args.models, speech, music, mr, 0, 1, 9)
    run("freeze", args.models, speech, frozen, 24, 7, 9)
    stream=root/"stream.f32"
    run("stream",args.models,speech,stream,9)
    music_rec=root/"music-reconstructed.f32"
    run("reconstruct",args.models,music,music_rec,9)
    q,m,f,ref=map(pcm,(low,mr,frozen,rec))
    assert rec.read_bytes()==decoded.read_bytes()
    assert len(ref)==len(a)==len(m)==len(q)==len(f)==len(pcm(stream))
    assert power(pcm(stream))>1e-6
    assert error(ref,q)>1e-6 and error(ref,m)>1e-6 and error(ref,f)>1e-6
    assert power(ref)>1e-6 and power(q)>1e-6 and power(m)>1e-6 and power(f)>1e-6
    data=packed.read_bytes();v,n,frames=struct.unpack_from("<III",data,8)
    assert data[:8]==b"SDAC44TK" and v==1 and n==len(a) and frames==(len(a)+511)//512
    assert len(data)==20+(frames*9*10+7)//8
    bad=root/"bad.sdac44";bad.write_bytes(data+b"x")
    run("decode",args.models,bad,root/"bad-output.f32",9,expect=False)
    assert not (root/"bad-output.f32").exists()
    run("decode",args.models,packed,decoded,9,expect=False)
    assert decoded.read_bytes()==rec.read_bytes()
    if args.stream_probe:
        subprocess.run([str(args.stream_probe),str(args.models),str(speech),str(music)],check=True,timeout=90)
    print(f"DAC44_CLI_PASS=1 samples={n} packed_bytes={len(data)} pcm16_ratio={n*2/len(data):.2f} speech_snr_db={10*math.log10(power(a)/error(a,ref)):.3f} music_snr_db={10*math.log10(power(pcm(music))/error(pcm(music),pcm(music_rec))):.3f}",flush=True)
if args.output:
    args.output.mkdir(parents=True,exist_ok=False)
    test(args.output)
else:
    with tempfile.TemporaryDirectory(prefix="dac44-cli-") as work:
        test(pathlib.Path(work))
