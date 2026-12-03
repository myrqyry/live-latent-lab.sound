"""Real local renderer bridge; private fixtures are supplied externally."""
import os, sys, unittest, wave, io
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from tts_worker import speech_options
from spectral_tts_worker import SpectralEngine

class SpectralTest(unittest.TestCase):
    def test_options(self):
        self.assertEqual(speech_options('spectral',{}),dict(pitch_ratio=1.,speed=1.,approximate_schwa=False))
        for bad in ({'speed':0.1},{'pitch_ratio':float('nan')},{'approximate_schwa':1},{'renderer':'untrusted'}):
            with self.assertRaises(ValueError):speech_options('spectral',bad)
    def test_real(self):
        root=os.environ.get('VOICE_SYNTH_DANDY_DATA')
        renderer=os.environ.get('SOUND_SPECTRAL_RENDERER')
        if not root or not renderer:self.skipTest('private fixtures not configured')
        e=SpectralEngine(Path(renderer),Path(root)/'Dandy_1065.plgfmt',Path(root)/'cmudict.rep')
        def render(options,text='Hello, Daisy!'):
            data=e.synthesize('spectral','default',text,options)
            with wave.open(io.BytesIO(data),'rb') as w:
                self.assertEqual((w.getframerate(),w.getnchannels(),w.getsampwidth()),(48000,1,2))
                return w.getnframes()
        self.assertEqual(render({}),48720)
        self.assertLess(render({'speed':1.5}),48720)
        with self.assertRaises(ValueError):render({},'zzzzzzzzzx')
        with self.assertRaises(ValueError):render({},'About a computer.')
        self.assertGreater(render({'approximate_schwa':True},'About a computer.'),1000)
        with self.assertRaises(ValueError):e.synthesize('spectral','other','Hello',{})
    def test_vocal(self):
        root=os.environ.get('VOICE_SYNTH_DANDY_DATA')
        renderer=os.environ.get('SOUND_SPECTRAL_RENDERER')
        if not root or not renderer:self.skipTest('private fixtures not configured')
        renderer=Path(renderer)
        e=SpectralEngine(renderer,Path(root)/'Dandy_1065.plgfmt',Path(root)/'cmudict.rep',renderer.with_name('pitched-score'))
        def render(text,options):
            with wave.open(io.BytesIO(e.synthesize('spectral_vocal','default',text,options)),'rb') as w:
                self.assertEqual((w.getframerate(),w.getnchannels(),w.getsampwidth()),(48000,1,2))
                return w.getnframes()
        self.assertEqual(render('AA:250:196 REST:100 IY:250:220',{}),28800)
        self.assertEqual(render('Daisy!',{'mode':'lyrics','melody':'196:250+220:200+246.94:300 261.63:400'}),62880)
        for text,opts in [('AA:250:NaN',{}),('Daisy!',{'mode':'lyrics','melody':'196:100'}),('AA:250:196',{'mode':'invalid'}),('AA:250:196',{'melody':'196:100'})]:
            with self.assertRaises(ValueError):render(text,opts)
    def test_multiple_banks(self):
        root=os.environ.get('VOICE_SYNTH_DANDY_DATA')
        renderer=os.environ.get('SOUND_SPECTRAL_RENDERER')
        if not root or not renderer:self.skipTest('private fixtures not configured')
        root=Path(root);renderer=Path(renderer)
        e=SpectralEngine(renderer,root/'Dandy_1065.plgfmt',root/'cmudict.rep',
                         renderer.with_name('pitched-score'),gotrax_bank=root/'Gotrax_1065.plgfmt')
        for model,phrase,options,frames in [
            ('spectral','Hello, Daisy! I love you.',{},90480),
            ('spectral_vocal','Daisy!',{'mode':'lyrics','melody':'@120 G3:1/2b+A3:0.5b+Bb3:1b C4:1b'},79680),
            ('spectral_vocal','AA:250:196 REST:100 IY:250:220',{},28800)]:
            default=e.synthesize(model,'default',phrase,options)
            alternate=e.synthesize(model,'gotrax',phrase,options)
            self.assertNotEqual(default,alternate)
            for data in (default,alternate):
                with wave.open(io.BytesIO(data),'rb') as w:
                    self.assertEqual((w.getframerate(),w.getnchannels(),w.getsampwidth(),w.getnframes()),(48000,1,2,frames))
                    self.assertTrue(any(w.readframes(frames)))
            self.assertEqual(default,e.synthesize(model,'default',phrase,options))
        for voice in ('../Gotrax_1065.plgfmt','unknown','/tmp/test'):
            with self.assertRaises(ValueError):e.synthesize('spectral',voice,'Hello',{})
        single=SpectralEngine(renderer,root/'Dandy_1065.plgfmt',root/'cmudict.rep')
        with self.assertRaises(ValueError):single.synthesize('spectral','gotrax','Hello',{})
if __name__=='__main__':unittest.main()
