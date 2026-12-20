"""Opt-in actual v4 worker qualification; no change to v2 test fixtures."""
import io
import os
from pathlib import Path
import sys
import tempfile
import unittest
import wave

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from scylla_tts_worker import ScyllaEngine
from tts_worker import speech_options


class V4Test(unittest.TestCase):
    def test_options(self):
        o = speech_options("scylla", {"generation": "v4", "punctuation_pause_ms": 260,
                                       "intensity": -1, "pace": .5, "model_pitch": 1})
        self.assertEqual((o["generation"], o["punctuation_pause_ms"], o["intensity"]), ("v4", 260, -1))
        self.assertEqual(speech_options("scylla", {})["generation"], "v2")
        for option in ({"generation": "v5"}, {"intensity": 3}, {"punctuation_pause_ms": 501},
                       {"model_pitch": True}, {"pace": float("nan")}):
            with self.assertRaises(ValueError):
                speech_options("scylla", option)

    @unittest.skipUnless(os.environ.get("SOUND_SCYLLA_V4_BUNDLE") and os.environ.get("SOUND_SCYLLA_V4_LIBRARY"), "explicit v4 model required")
    def test_real_worker(self):
        import numpy as np
        from scyllasband.native import NativeRuntime, load_library
        from scyllasband.voice_blend import Blend
        from scyllasband.voice_studio import DesignBook
        bundle = Path(os.environ["SOUND_SCYLLA_V4_BUNDLE"])
        library = Path(os.environ["SOUND_SCYLLA_V4_LIBRARY"])
        with tempfile.TemporaryDirectory(prefix="sound-v4-test-", dir=bundle.parent) as tmp:
            root = Path(tmp)
            designs = root / "designs"
            designs.mkdir()
            text = "Haha, hello! Wait. Hello?"
            def pcm(data):
                with wave.open(io.BytesIO(data), "rb") as f:
                    self.assertEqual((f.getframerate(), f.getnchannels(), f.getsampwidth()), (24000, 1, 2))
                    x = np.frombuffer(f.readframes(f.getnframes()), dtype="<i2")
                    self.assertGreater(np.max(np.abs(x.astype(np.int32))), 100)
                    return x
            with ScyllaEngine(bundle, library, designs, root/"preview", generation="v4") as engine:
                params = {"generation": "v4", "speed": .85}
                normal = engine.synthesize("scylla", "scylla", text, params)
                self.assertEqual(normal, engine.synthesize("scylla", "scylla", text, params))
                self.assertEqual(normal, engine.synthesize("scylla", "scylla", text,
                    {**params, "mode": "blend", "blend": 0}))
                raised = engine.synthesize("scylla", "scylla", text, {**params, "punctuation_pause_ms": 500})
                self.assertGreater(len(pcm(raised)), len(pcm(normal)))
                self.assertEqual(normal, engine.synthesize("scylla", "scylla", text, params))
                styled = engine.synthesize("scylla", "scylla", text, {**params, "style": "Custom",
                                             "intensity": 1, "pace": .5, "model_pitch": 1, "auto_intensity": False, "auto_pace": False, "auto_pitch": False})
                self.assertNotEqual(styled, normal)
                with self.assertRaisesRegex(ValueError, "generation"):
                    engine.synthesize("scylla", "scylla", text, {})
                blend = {**params, "mode": "blend", "blend": .4}
                mixed = engine.synthesize("scylla", "scylla", text, blend)
                self.assertNotEqual(mixed, normal)
                stamp = (engine._owned_blend/"bundle"/"manifest.json").stat().st_mtime_ns
                self.assertEqual(mixed, engine.synthesize("scylla", "scylla", text, blend))
                self.assertEqual(stamp, (engine._owned_blend/"bundle"/"manifest.json").stat().st_mtime_ns)
                DesignBook([Blend("silk", "scylla", "gwen", .4)]).save(designs/"voice.json")
                self.assertEqual(mixed, engine.synthesize("scylla", "scylla", text,
                    {**params, "mode": "recipe", "recipe": "voice.json", "design": "silk"}))
                with NativeRuntime(bundle, backend="litert", library=load_library("litert",library), threads=2) as rt:
                    r = rt.render_records([dict(text=text,voice="scylla",language="en_us")], seed=5,steps=4,sampler="heun",speed=.85)
                    self.assertTrue(np.array_equal(pcm(normal), np.rint(np.clip(r.audio,-1,1)*32767).astype("<i2")))
            self.assertFalse(list((root/"preview").glob("blend-*")))


if __name__ == "__main__":
    unittest.main()
