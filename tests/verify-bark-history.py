"""Real shared model, two synthetic history presets, and default isolation."""
import io,sys,wave
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from bark_tts_worker import Engine
worker,model,history,out=sys.argv[1:]
out=Path(out);out.mkdir(exist_ok=True,parents=True)
engine=Engine(worker,model,'cuda-hybrid',history_dir=history)
def render(voice,text):
    audio=engine.synthesize('bark',voice,text,{})
    with wave.open(io.BytesIO(audio)) as w:
        assert w.getframerate()==24000 and w.getnframes()>2400 and any(w.readframes(w.getnframes()))
    return audio
try:
    text='Hello, this is a local audio test.'
    base=render('default',text);pid=engine.child.pid
    a=render('en_speaker_0',text);b=render('en_speaker_1',text)
    assert len({base,a,b})==3
    assert render('en_speaker_0',text)==a
    assert render('default',text)==base and engine.child.pid==pid
    for voice in ('../default','en_speaker_9'):
        try:render(voice,text)
        except ValueError:pass
        else:raise AssertionError('Unqualified preset admitted')
    assert engine.child.pid==pid
    for name,wav in [('default',base),('speaker0',a),('speaker1',b)]:
        (out/(name+'.wav')).write_bytes(wav)
    for v in ('en_speaker_0','en_speaker_1'):
        (out/(v+'-second.wav')).write_bytes(render(v,'The weather is lovely today.'))
    print('BARK_HISTORY_REAL_PASS',pid,flush=True)
finally:engine.close()
