"""Scylla worker strict option contract and optional real model qualification."""
import io
import os
from pathlib import Path
import sys
import tempfile
import unittest
import wave
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))
from tts_worker import speech_options
from scylla_tts_worker import ScyllaEngine

class ScyllaTest(unittest.TestCase):
    def test_options(self):
        o=speech_options("scylla",{})
        self.assertEqual((o["mode"],o["style"],o["language"],o["steps"]),("trained","Neutral","auto",4))
        for opts in ({"mode":"cloud"},{"identity":1.1},{"pitch":5},{"steps":0},{"energy":4},
                     {"seed":True},{"style":"bad"},{"language":"en-US"},{"download":True}):
            with self.assertRaises(ValueError):speech_options("scylla",opts)
    def test_real(self):
        source=os.environ.get("SOUND_SCYLLA_BUNDLE")
        library=os.environ.get("SOUND_SCYLLA_LIBRARY")
        if not source or not library:self.skipTest("explicit Scylla runtime not configured")
        from scyllasband.voice_blend import Mixture
        from scyllasband.voice_studio import DesignBook
        from scyllasband.voice_style import VoiceStyle,save_style
        from scyllasband.voice_explorer import measure_audio
        import numpy as np
        with tempfile.TemporaryDirectory(prefix="sound-scylla-test-") as tmp:
            root=Path(tmp);designs=root/"designs";designs.mkdir()
            b=Mixture("trio",("scylla","gwen","poppy"),(.2,.3,.5),vocoder=(0,1,0))
            DesignBook([b]).save(designs/"voices.json")
            save_style(VoiceStyle(pitch=2,air=2),designs/"style.json")
            with ScyllaEngine(Path(source),Path(library),designs,root/"preview",threads=2) as engine:
                def render(options,voice="scylla"):
                    data=engine.synthesize("scylla",voice,"Hello there. I have something wonderful to tell you.",options)
                    with wave.open(io.BytesIO(data),"rb") as f:
                        self.assertEqual((f.getframerate(),f.getnchannels(),f.getsampwidth()),(24000,1,2))
                        x=np.frombuffer(f.readframes(f.getnframes()),dtype="<i2").astype(np.float32)/32768
                    self.assertGreater(float(np.max(np.abs(x))),.01)
                    return data,measure_audio(x,24000)
                neutral,_=render({})
                self.assertEqual(neutral,render({"mode":"blend","parent_b":"gwen","blend":0})[0])
                self.assertEqual(render({},voice="gwen")[0],render({"mode":"blend","parent_b":"gwen","blend":1})[0])
                self.assertNotEqual(neutral,render({"mode":"blend","parent_b":"gwen","blend":.4,"independent":True,"identity":.2,"prosody":.8,"vocoder":.5})[0])
                opts={"mode":"recipe","recipe":"voices.json","design":"trio"}
                recipe,base=render(opts)
                self.assertNotEqual(neutral,recipe)
                styled,metrics=render({**opts,"style":"File","style_file":"style.json"})
                self.assertNotEqual(styled,recipe)
                self.assertGreater(metrics["pitch_hz"],base["pitch_hz"])
                for bad in ({"mode":"recipe","recipe":"../outside.json","design":"trio"},
                            {**opts,"design":"missing"},{"mode":"blend","parent_b":"scylla"},
                            {"mode":"blend","parent_b":"ink","language":"en_us"}):
                    with self.assertRaises(ValueError):render(bad)
                self.assertEqual(neutral,render({})[0])
                self.assertIsNotNone(engine.preview)
                print("SOUND_SCYLLA_REAL_WORKER_PASS=1")
if __name__=="__main__":unittest.main()
