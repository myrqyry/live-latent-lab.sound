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
    def test_multi_parent_options(self):
        from scylla_tts_worker import mixture_weights
        o=speech_options("scylla",{"mode":"trio","parent_c":"poppy","blend":.5,"blend_c":.5})
        self.assertEqual(mixture_weights(o,"blend"),(.25,.25,.5))
        o=speech_options("scylla",{"mode":"quartet","blend":.5,"blend_c":.5,"blend_d":.5})
        self.assertEqual(mixture_weights(o,"blend"),(.125,.125,.25,.5))
        for opts in ({"blend_c":-1},{"prosody_d":1.01},{"identity_c":True}):
            with self.assertRaises(ValueError):speech_options("scylla",opts)
        o=speech_options("scylla",{"mode":"quartet","identity_d":1})
        self.assertEqual(mixture_weights(o,"identity"),(0.,0.,0.,1.))
    def test_expressive_audition(self):
        source=os.environ.get("SOUND_SCYLLA_BUNDLE")
        library=os.environ.get("SOUND_SCYLLA_LIBRARY")
        if not source or not library:self.skipTest("explicit Scylla runtime not configured")
        from scyllasband.voice_blend import Blend
        from scyllasband.voice_studio import DesignBook
        from unittest.mock import patch
        with tempfile.TemporaryDirectory(prefix="sound-scylla-style-") as tmp:
            root=Path(tmp);designs=root/"designs";designs.mkdir()
            design={"name":"style-voice","a":"scylla","b":"gwen","weight":.4}
            DesignBook([Blend(**design)]).save(designs/"voice.json")
            with ScyllaEngine(source,library,designs,root/"preview",threads=2) as e:
                opts=dict(design=design,language="en_us",text="Hello world.")
                neutral=e.audition(opts)
                styled=e.audition({**opts,"style":"Lower pitch"})
                self.assertNotEqual(neutral,styled)
                self.assertEqual(styled,e.synthesize("scylla","scylla",opts["text"],
                    {"mode":"recipe","recipe":"voice.json","design":"style-voice","language":"en_us","style":"Lower pitch"}))
                with patch.object(e.preview,"render",wraps=e.preview.render) as renders:
                    self.assertEqual(styled,e.audition({**opts,"style":"Lower pitch"}))
                    self.assertEqual(neutral,e.audition({**opts,"style":"Neutral"}))
                    self.assertEqual(renders.call_count,0)
                    self.assertNotEqual(styled,e.audition({**opts,"style":"Higher pitch"}))
                    self.assertEqual(renders.call_count,1)
                for bad in ("File","Custom","unknown",None,[]):
                    with self.assertRaises(ValueError):e.audition({**opts,"style":bad})
                print("SOUND_SCYLLA_EXPRESSIVE_AUDITION_PASS=1")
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
                params=dict(language="en_us",count=3,parent_count=3,seed=23,alpha=1,text="Hello world.")
                import time
                from unittest.mock import patch
                start=time.perf_counter()
                report=engine.discover(params)
                first_ms=(time.perf_counter()-start)*1000
                with patch.object(engine.preview,"render",wraps=engine.preview.render) as renders:
                    start=time.perf_counter()
                    self.assertEqual(report,engine.discover(params))
                    repeat_ms=(time.perf_counter()-start)*1000
                    self.assertEqual(renders.call_count,0)
                    candidate=report["candidates"][0]["design"]
                    opts={"design":candidate,"language":"en_us","text":"Hello world."}
                    cached=engine.audition(opts)
                    self.assertEqual(cached,engine.audition({**opts,"design":{**candidate,"name":"alias"}}))
                    self.assertEqual(renders.call_count,0)
                    fresh=engine.audition({**opts,"text":"A different passage."})
                    self.assertNotEqual(cached,fresh)
                    self.assertEqual(renders.call_count,1)
                    self.assertEqual(fresh,engine.audition({**opts,"text":"A different passage."}))
                    self.assertEqual(renders.call_count,1)
                    # Ordinary source speech is not cached; compare independent synthesis.
                    self.assertEqual(cached,engine._render(engine._design(candidate),"en_us","Hello world."))
                    self.assertEqual(renders.call_count,2)
                print(f"SOUND_SCYLLA_AUDITION_CACHE_PASS=1 initial_ms={first_ms:.1f} repeat_ms={repeat_ms:.1f} repeat_native_calls=0")

                self.assertEqual(len(report["candidates"]),3)
                for row in report["candidates"]:
                    self.assertGreater(row["metrics"]["duration_s"],0)
                    self.assertGreater(row["metrics"]["centroid_hz"],0)
                design=report["candidates"][0]["design"]
                saved=engine.save_design({"design":design,"name":"favorite.json"})
                audition=engine.audition({"design":design,"language":"en_us","text":"Hello world."})
                collection=engine.review_collection({"collection":saved["recipe"]})
                self.assertEqual(collection["count"],1)
                self.assertEqual(collection["entries"][0]["design"],design)
                original=Path(saved["recipe"]).read_bytes()
                add=dict(collection=saved["recipe"],name="combined-voices.json",action="add",design=report["candidates"][1]["design"])
                combined=engine.edit_collection(add)
                self.assertEqual(combined["count"],2)
                self.assertEqual(Path(saved["recipe"]).read_bytes(),original)
                with self.assertRaises(ValueError):engine.edit_collection({**add,"design":design,"name":"duplicate-voice.json"})
                with self.assertRaises(FileExistsError):engine.edit_collection(add)
                renamed=engine.edit_collection(dict(collection=combined["collection"],name="renamed.json",action="rename",id=design["name"],new_id="custom-voice"))
                self.assertEqual(renamed["entries"][0]["design"]["name"],"custom-voice")
                rendered=engine.render_collection(dict(collection=renamed["collection"],id="custom-voice",language="en_us",text="Hello world."))
                self.assertEqual(rendered["recipe"],renamed["collection"])
                self.assertEqual(len(rendered["candidates"]),1)
                self.assertEqual(engine.audition({"design":rendered["candidates"][0]["design"],"language":"en_us","text":"Hello world."}),audition)
                changed={"name":"custom-voice","parents":["scylla","gwen","poppy"],"weights":[.2,.3,.5],"identity":[0,1,0],"prosody":[.5,.5,0],"vocoder":[1,0,0]}
                edit=dict(collection=renamed["collection"],name="edited.json",action="replace",id="custom-voice",design=changed)
                original_book=Path(renamed["collection"]).read_bytes()
                edited=engine.edit_collection(edit)
                self.assertEqual(edited["count"],2)
                self.assertEqual(edited["entries"][0]["design"],{k:tuple(v) if isinstance(v,list) else v for k,v in changed.items()})
                self.assertEqual(edited["entries"][1],renamed["entries"][1])
                self.assertEqual(Path(renamed["collection"]).read_bytes(),original_book)
                actual=engine.audition({"design":changed,"language":"en_us","text":"Hello world."})
                self.assertEqual(actual,engine.synthesize("scylla","scylla","Hello world.",{"mode":"recipe","recipe":edited["collection"],"design":"custom-voice","language":"en_us"}))
                self.assertNotEqual(actual,audition)
                for invalid in ({**changed,"name":"different"},{**changed,"weights":[0,0,0]},{**changed,"parents":["scylla","scylla","poppy"]}):
                    with self.assertRaises(ValueError):engine.edit_collection({**edit,"design":invalid,"name":"invalid-edit.json"})
                from scyllasband import NativeScyllasBandRuntime, SynthesisRequest
                from unittest.mock import patch
                import shutil
                export=dict(collection=edited["collection"],name="custom-export")
                for bad in ("../outside","/tmp/outside",".hidden","a/b"):
                    with self.assertRaises(ValueError):engine.export_collection({**export,"name":bad})
                with patch("scylla_tts_worker.shutil.disk_usage",return_value=shutil._ntuple_diskusage(100,100,0)):
                    with self.assertRaises(OSError):engine.export_collection(export)
                out=engine.export_collection(export)
                path=Path(out["bundle"])
                self.assertEqual(path,designs/"exports"/"custom-export")
                self.assertEqual(out["voices"],16)
                with NativeScyllasBandRuntime.from_bundle(path,library=library,threads=2) as runtime:
                    result=runtime.synthesize(SynthesisRequest("Hello world.","custom-voice",language="en_us",seed=5,steps=4,sampler="heun"))
                    with wave.open(io.BytesIO(actual),"rb") as f:
                        self.assertEqual(f.readframes(f.getnframes()),np.rint(np.clip(result.audio,-1,1)*32767).astype("<i2").tobytes())
                with self.assertRaises(FileExistsError):engine.export_collection(export)
                self.assertEqual(Path(renamed["collection"]).read_bytes(),original_book)
                print("SOUND_SCYLLA_EXPORT_PASS=1")
                print("SOUND_SCYLLA_WEIGHT_EDIT_PASS=1")
                removed=engine.edit_collection(dict(collection=renamed["collection"],name="removed-voice.json",action="remove",id="custom-voice"))
                self.assertEqual(removed["count"],1)
                self.assertEqual(removed["entries"][0]["design"],add["design"])
                with self.assertRaises(ValueError):engine.review_collection({"collection":"../outside.json"})
                print("SOUND_SCYLLA_COLLECTION_PASS=1")

                self.assertEqual(audition,engine.synthesize("scylla","scylla","Hello world.",
                    {"mode":"recipe","recipe":saved["recipe"],"design":design["name"],"language":"en_us"}))
                with self.assertRaises(FileExistsError):engine.save_design({"design":design,"name":"favorite.json"})
                with self.assertRaises(ValueError):engine.save_design({"design":design,"name":"../outside.json"})
                for invalid in ({"count":7},{"count":True},{"text":""},{"language":"auto"}):
                    with self.assertRaises(ValueError):engine.discover({**params,**invalid})
                from scyllasband.voice_preferences import PreferenceProfile,guided_discovery
                profile=PreferenceProfile()
                profile.rate(b,"en_us",1)
                profile.save(designs/"profile.json")
                guided=engine.discover({**params,"profile":"profile.json"})
                expected=guided_discovery(engine.voices,"en_us",profile,count=3,parent_count=3,seed=23,alpha=1)
                self.assertEqual({r["design"]["name"] for r in guided["candidates"]},{r.name for r in expected})
                self.assertNotEqual(guided,report)
                feedback={"design":design,"language":"en_us","value":1,"profile":"","name":"rated.json"}
                rated=engine.rate_design(feedback)
                self.assertEqual(rated["count"],1)
                loaded=PreferenceProfile.load(designs/"rated.json")
                self.assertEqual(loaded.rating(engine._design(design),"en_us"),1)
                review=engine.review_profile({"profile":"rated.json"})
                self.assertEqual(review["count"],1)
                self.assertEqual(review["entries"][0]["value"],1)
                self.assertEqual(review["entries"][0]["locale"],"en_us")
                self.assertEqual(review["entries"][0]["design"],design)
                for bad in ("../outside.json","voices.json"):
                    with self.assertRaises(ValueError):engine.review_profile({"profile":bad})
                # Review is read-only and never initializes or modifies an audio render.
                self.assertEqual(review,engine.review_profile({"profile":review["profile"]}))
                other=report["candidates"][1]["design"]
                combined=engine.rate_design({**feedback,"design":other,"value":-1,"profile":rated["profile"],"name":"combined.json"})
                self.assertEqual(combined["count"],2)
                original_bytes=(designs/"combined.json").read_bytes()
                removed=engine.rate_design({**feedback,"profile":combined["profile"],"name":"removed.json","value":0})
                self.assertEqual(removed["count"],1)
                self.assertEqual(removed["entries"][0]["design"],other)
                self.assertEqual(removed["entries"][0]["value"],-1)
                self.assertEqual((designs/"combined.json").read_bytes(),original_bytes)
                print("SOUND_SCYLLA_PROFILE_REVIEW_PASS=1")


                rejected=engine.rate_design({**feedback,"profile":rated["profile"],"name":"rejected.json","value":-1})
                self.assertEqual(PreferenceProfile.load(designs/"rejected.json").rating(engine._design(design),"en_us"),-1)
                self.assertEqual(audition,engine.audition({"design":design,"language":"en_us","text":"Hello world."}))
                cleared=engine.rate_design({**feedback,"profile":rejected["profile"],"name":"cleared.json","value":0})
                self.assertEqual(cleared["count"],0)
                self.assertEqual(len(PreferenceProfile.load(designs/"rated.json").entries),1)
                with self.assertRaises(FileExistsError):engine.rate_design(feedback)
                with self.assertRaises(ValueError):engine.rate_design({**feedback,"name":"../bad.json"})
                from scyllasband.voice_explorer import variations
                opts=dict(design=design,language="en_us",text="Hello world.",count=3,seed=21,radius=.2)
                nearby=engine.explore_variations(opts)
                self.assertEqual({r["design"]["name"] for r in nearby["candidates"]},
                    {r.name for r in variations(engine._design(design),count=3,seed=21,radius=.2)})
                for row in nearby["candidates"]:
                    self.assertEqual(row["design"]["parents"],design["parents"])
                    self.assertLessEqual(sum(abs(x-y) for x,y in zip(row["design"]["weights"],design["weights"])),.4+1e-12)
                print("SOUND_SCYLLA_FEEDBACK_VARIATIONS_PASS=1")
                print("SOUND_SCYLLA_EXPLORER_REAL_PASS=1")
                neutral,_=render({})
                self.assertEqual(neutral,render({"mode":"blend","parent_b":"gwen","blend":0})[0])
                self.assertEqual(render({},voice="gwen")[0],render({"mode":"blend","parent_b":"gwen","blend":1})[0])
                self.assertNotEqual(neutral,render({"mode":"blend","parent_b":"gwen","blend":.4,"independent":True,"identity":.2,"prosody":.8,"vocoder":.5})[0])
                opts={"mode":"recipe","recipe":"voices.json","design":"trio"}
                recipe,base=render(opts)
                self.assertNotEqual(neutral,recipe)
                trio={"mode":"trio","parent_b":"gwen","parent_c":"poppy","blend":.6,"blend_c":.5,
                      "independent":True,"identity":.6,"identity_c":.5,"prosody":.6,"prosody_c":.5,
                      "vocoder":1.,"vocoder_c":0.}
                self.assertEqual(recipe,render(trio)[0])
                quartet={"mode":"quartet","parent_b":"gwen","parent_c":"poppy","parent_d":"felix","blend":.5,"blend_c":.5,"blend_d":.5}
                self.assertNotEqual(neutral,render(quartet)[0])
                self.assertEqual(render({},voice="felix")[0],render({**quartet,"blend_d":1.})[0])
                with self.assertRaises(ValueError):render({**quartet,"parent_d":"gwen"})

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
