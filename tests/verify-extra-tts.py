"""New speech engines must fail closed without qualified local assets."""
import pathlib,sys,tempfile,unittest
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]/'tools'))
from tts_worker import Engine,speech_options
class TestExtraSpeech(unittest.TestCase):
    def test_options(self):
        self.assertEqual(speech_options('kitten2',{}),{'seed':42,'preset':'stable'})
        self.assertEqual(speech_options('moss',{}),{'seed':42})
        for model,opts in [('kitten2',{'preset':'anything'}),('kitten2',{'seed':True}),('moss',{'seed':-1}),('moss',{'url':'https://bad'})]:
            with self.subTest(model=model,opts=opts),self.assertRaises(ValueError):speech_options(model,opts)
    def test_unavailable_does_not_fallback(self):
        with tempfile.TemporaryDirectory() as d:
            e=Engine('reader',pathlib.Path(d),'cpu')
            for model,voice in [('kitten2','Luna'),('moss','Ava')]:
                self.assertFalse(e.supports(model))
                with self.assertRaises(ValueError):e.synthesize(model,voice,'Hello.')
            self.assertEqual(e.models,{})
    def test_pinned_assets_and_text_limits(self):
        import hashlib,json,time
        from extra_tts import QualifiedAssets,validate
        with tempfile.TemporaryDirectory() as d:
            root=pathlib.Path(d);a=root/'assets';a.mkdir();p=a/'model';p.write_bytes(b'original')
            (root/'model-pins.json').write_text(json.dumps({'kitten2':{'model':{'size':8,'sha256':hashlib.sha256(b'original').hexdigest()}}}))
            q=QualifiedAssets(a,root,'kitten2')
            q.verify(None,time.monotonic()+2)
            p.write_bytes(b'changed!')
            with self.assertRaises(ValueError):q.verify(None,time.monotonic()+2)
        for model,voice,text in [('kitten2','invalid','Hi'),('moss','Ava','x'*129),('kitten2','Luna','\x00'),('moss','Ava','  ')]:
            with self.subTest(model=model,voice=voice,text=text),self.assertRaises(ValueError):validate(model,voice,text)
if __name__=='__main__':unittest.main()
