"""Model-backed local reader acceptance; no external service or real-person reference."""
import base64, http.client, io, json, re, sys, tempfile, wave
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from tts_worker import Engine, speech_options

native = '--native' in sys.argv
binary, models, reference = map(Path, [a for a in sys.argv[1:] if a != '--native'])
config = {'zonos_server': binary}
if native:
    config['zonos_native_root'] = models
else:
    config.update(zonos_backbone=models/'ZONOS3-Mini-Q8_0.gguf',
                  zonos_mmproj=models/'mmproj-ZONOS3-Mini-F32.gguf')
engine = Engine('reader', models, 'cpu', **config)
assert engine.supports('zonos3') and not Engine('reader',models).supports('zonos3')
assert not Engine('chatterbox', models, **config).supports('zonos3')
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
        conn.request('POST','/v2/generate' if native else '/tts',json.dumps({'input':'Unauthorized request'}),{'Content-Type':'application/json'})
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
    if native:
        catalog = (Path(__file__).resolve().parents[1]/'src/framework/tts_voice_catalog.hpp').read_text().split('ScyllaVoices')[0]
        assert set(re.findall(r'\{"([^"]+)",',catalog)) == set(w.voices)
        # Same text, same seed, same speaker; every control changes generation,
        # not just the request metadata or output length bookkeeping.
        for opts in ({'valence':3.2,'arousal':3.2},{'valence':-2,'arousal':-2},
                     {'projection':-1.5},{'pitch':2},{'intonation':-2},
                     {'softness':4},{'liveliness':3}):
            assert audio(voice,text,seed=42,**opts)!=first,opts
        clone=audio(voice,text,seed=42,reference_path=str(reference))
        for key,value in [('pitch',2),('intonation',-2),('softness',4)]:
            assert w.payload(voice,text,speech_options('zonos3',{key:value}))['speaker_mode']=='embedding'
            assert audio(voice,text,seed=42,reference_path=str(reference),**{key:value})!=clone,key
        assert audio(voice,'안녕하세요. 음성 합성 테스트입니다.',seed=42,language='ko')!=first
        opts={'valence':2,'arousal':2}
        pcm=b''.join(engine.stream('zonos3',voice,text,opts))
        assert len(pcm)>88200 and len(pcm)%2==0 and any(pcm)
        assert pcm==b''.join(engine.stream('zonos3',voice,text,opts))
        assert pcm!=b''.join(engine.stream('zonos3',voice,text,{}))
        span_options={'phrase_style':'whisper','phrase_spans':[{'start':10,'end':22}]}
        whispered=audio(voice,text,seed=42,**span_options)
        assert whispered!=first and whispered==audio(voice,text,seed=42,**span_options)
        for style in ('emphasis','excited','calm'):
            assert audio(voice,text,seed=42,phrase_style=style,phrase_spans=[{'start':10,'end':22}])!=first,style
        for invalid in ([{'start':22,'end':10}],[{'start':0,'end':100}],[{'start':0,'end':5},{'start':4,'end':8}],[{'start':False,'end':5}]):
            try:audio(voice,text,phrase_style='whisper',phrase_spans=invalid)
            except ValueError:pass
            else:raise AssertionError('Invalid span accepted')
        print('ZONOS_NATIVE_PHRASE_PASS styles=4 deterministic=1 invalid=1',flush=True)
        print('ZONOS_NATIVE_STEERING_PASS controls=7 catalog=27 stream=1',flush=True)
    else:
        # The already-installed configuration is a migration bridge, not
        # an alternative that silently ignores a native-only control.
        try:audio(voice,text,valence=2)
        except ValueError:pass
        else:raise AssertionError('Legacy runtime ignored steering')
    assert w.child.pid==pid
    for opts in ({'speed':0},{'language':'invalid'},{'temperature':float('nan')},{'top_p':.9},{'valence':5},{'projection':-2}):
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
