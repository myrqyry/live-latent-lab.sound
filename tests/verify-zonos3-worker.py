"""Model-backed local reader acceptance; no external service or real-person reference."""
import base64, http.client, io, json, sys, tempfile, wave
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from tts_worker import Engine, speech_options

binary, models, reference = map(Path, sys.argv[1:])
engine=Engine('reader',models,'cpu',zonos_server=binary,
              zonos_backbone=models/'ZONOS3-Mini-Q8_0.gguf',
              zonos_mmproj=models/'mmproj-ZONOS3-Mini-F32.gguf')
assert engine.supports('zonos3') and not Engine('reader',models).supports('zonos3')
assert not Engine('chatterbox',models,zonos_server=binary,zonos_backbone=models,zonos_mmproj=models).supports('zonos3')
def audio(voice,text,**opts):
    blob=engine.synthesize('zonos3',voice,text,opts)
    with wave.open(io.BytesIO(blob)) as w:
        assert (w.getframerate(),w.getnchannels(),w.getsampwidth())==(44100,1,2)
        assert 4410<w.getnframes()<44100*40 and any(w.readframes(w.getnframes()))
    return blob
try:
    engine.retention.acquire('zonos3','test',0)
    voice='Savannah_en-American_F_1'; text='This is a local speech synthesis test.'
    first=audio(voice,text,seed=42);w=engine.models['zonos3'];pid=w.child.pid
    conn=http.client.HTTPConnection('127.0.0.1',w.port,timeout=5)
    try:
        conn.request('POST','/tts',json.dumps({'input':'Unauthorized request'}),{'Content-Type':'application/json'})
        response=conn.getresponse();assert response.status in (401,403),response.status
    finally:conn.close()
    # Reference uploads must contain only validated PCM, not unrelated bytes
    # after the RIFF payload or arbitrary metadata from the input container.
    with tempfile.TemporaryDirectory() as d:
        extra=Path(d)/'extra.wav';extra.write_bytes(reference.read_bytes()+b'UNRELATED_REFERENCE_TRAILER')
        sanitized=base64.b64decode(w.reference(str(extra)))
        assert b'UNRELATED_REFERENCE_TRAILER' not in sanitized
    assert len(w.voices)==27 and audio(voice,text,seed=42)==first
    assert audio('Imogen_en-British_F_1',text,seed=42)!=first
    assert audio(voice,'Hola, esta es una prueba.',language='es')!=first
    assert audio(voice,'A new sentence from the reference.',reference_path=str(reference))!=first
    assert w.child.pid==pid
    for opts in ({'speed':0},{'language':'invalid'},{'temperature':float('nan')},{'top_p':.9}):
        try:speech_options('zonos3',opts)
        except ValueError:pass
        else:raise AssertionError('invalid option accepted')
    for voice_,opts in [('invalid',{}),(voice,{'reference_path':'/dev/null'})]:
        try:audio(voice_,text,**opts)
        except ValueError:pass
        else:raise AssertionError('invalid voice or reference accepted')
    assert engine.models['zonos3'].child.pid==pid
    w.child.kill();w.child.wait()
    try:audio(voice,text)
    except RuntimeError:pass
    else:raise AssertionError('dead worker accepted')
    assert 'zonos3' not in engine.models
    audio(voice,'Recovery works.');w=engine.models['zonos3'];assert w.child.pid!=pid
    engine.retention.release('zonos3','test');engine.sweep()
    assert 'zonos3' not in engine.models and w.child.poll() is not None
    print('ZONOS3_WORKER_PASS resident=1 voices=27 clone=1 deterministic=1 recovery=1 eviction=1')
finally:
    for w in engine.models.values():w.close()
