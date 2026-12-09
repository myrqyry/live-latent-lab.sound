#!/usr/bin/env python3
"""Real-weight audio-to-MIDI check, with independent Standard MIDI parsing."""
import argparse
import pathlib
import subprocess
import tempfile
import os
import numpy as np
import mido

parser=argparse.ArgumentParser()
parser.add_argument("worker")
parser.add_argument("model")
parser.add_argument("scratch")
parser.add_argument("device",choices=["cpu","cuda-hybrid"])
args=parser.parse_args()
repo=pathlib.Path(__file__).resolve().parents[1]
wrapper=repo/"tools/basic-pitch/transcribe.sh"
rate=22050
expected=[(60,.25,2.9),(64,.25,2.9),(67,.25,2.9),(69,3.15,4.6)]
with tempfile.TemporaryDirectory(dir=args.scratch,prefix="pitch-real-") as tmp:
    p=pathlib.Path(tmp)
    pcm=np.zeros(rate*5,np.float32)
    for pitch,start,end in expected:
        t=np.arange(round((end-start)*rate))/rate
        f=440*2**((pitch-69)/12)
        y=sum(np.sin(2*np.pi*f*h*t)/h**1.5 for h in range(1,5))
        env=np.minimum(1,t/.025)*np.minimum(1,np.maximum(0,(end-start-t)/.04))
        i=round(start*rate);pcm[i:i+len(t)]+=.13*y*env
    # Test the user-facing decoder on WAV at a different input rate.
    import wave
    with wave.open(str(p/"chords.wav"),"wb") as wav:
        wav.setnchannels(1);wav.setsampwidth(2);wav.setframerate(rate)
        wav.writeframes((pcm*32767).astype("<i2").tobytes())
    subprocess.run(["ffmpeg","-nostdin","-v","error","-i",str(p/"chords.wav"),"-ar","48000","-ac","2",str(p/"input.wav")],check=True)
    env=dict(os.environ,SOUND_BASIC_PITCH_SCRATCH=tmp)
    def transcribe(input,output,success=True,settings=()):
        result=subprocess.run([str(wrapper),args.worker,args.model,str(input),str(output),"--"+args.device,*settings],env=env,text=True,capture_output=True)
        if success:
            assert result.returncode==0,result.stderr
            print(result.stdout,end="")
        else:
            assert result.returncode!=0,(result.stdout,result.stderr)
        return result
    def parse(path):
        midi=mido.MidiFile(path);time=0.;active={};notes=[]
        for msg in midi:
            time+=msg.time
            if msg.type=="note_on" and msg.velocity:
                assert msg.note not in active
                active[msg.note]=(time,msg.velocity)
            elif msg.type=="note_off" or (msg.type=="note_on" and not msg.velocity):
                start,velocity=active.pop(msg.note)
                assert time>start
                notes.append((msg.note,start,time,velocity))
        assert not active
        return notes
    out=p/"chords.mid"
    transcribe(p/"input.wav",out)
    notes=parse(out)
    for pitch,start,end in expected:
        assert any(n[0]==pitch and abs(n[1]-start)<.12 and abs(n[2]-end)<.16 for n in notes),(pitch,notes)
    # Neural estimation is imperfect; report the false positives explicitly.
    extra=[n for n in notes if n[0] not in {v[0] for v in expected}]
    print("EXPECTED_NOTES_RECOVERED",len(expected),"EXTRA_NOTES",len(extra),extra)
    transcribe(p/"input.wav",p/"strict.mid",settings=(".6",".6","128"))
    strict=parse(p/"strict.mid")
    assert len(strict)==len(expected),strict
    for pitch,start,end in expected:
        assert any(n[0]==pitch and abs(n[1]-start)<.12 and abs(n[2]-end)<.16 for n in strict)
    print("STRICT_FIXTURE_NOTE_MATCH",len(strict))
    with wave.open(str(p/"silence.wav"),"wb") as wav:
        wav.setnchannels(1);wav.setsampwidth(2);wav.setframerate(rate)
        wav.writeframes(bytes(rate*2*2))
    transcribe(p/"silence.wav",p/"silence.mid")
    assert parse(p/"silence.mid")==[]
    original=out.read_bytes();transcribe(p/"input.wav",out,False);assert out.read_bytes()==original
    bad=p/"bad.f32";np.array([float("nan")],dtype="<f4").tofile(bad)
    result=subprocess.run([args.worker,args.model,str(bad),str(p/"bad.mid"),"--"+args.device],capture_output=True)
    assert result.returncode!=0 and not (p/"bad.mid").exists()
    good=p/"good.f32";pcm.tofile(good)
    result=subprocess.run([args.worker,str(p/"missing.onnx"),str(good),str(p/"missing.mid"),"--"+args.device],capture_output=True)
    assert result.returncode!=0 and not (p/"missing.mid").exists()
print("BASIC_PITCH_REAL_MIDI_PASS",args.device)
