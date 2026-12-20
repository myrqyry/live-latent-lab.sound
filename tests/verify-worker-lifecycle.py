"""Sound worker lifecycle regressions; no weights, downloads, or installed changes."""
from dataclasses import dataclass
import os
from pathlib import Path
import select
import subprocess
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import scylla_tts_worker
import tts_worker


def serve_fixture(root):
    class Worker:
        def __init__(self, key):
            self.key = key
            self.child = subprocess.Popen([sys.executable, "-c", "import time; time.sleep(60)"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            (root / (key + ".pid")).write_text(str(self.child.pid))

        def close(self):
            self.child.terminate()
            self.child.wait(timeout=3)
            (root / (self.key + ".closed")).touch()

    original = tts_worker.Engine
    class FixtureEngine(original):
        def __init__(self, *args, **kwargs):
            super().__init__(*args, **kwargs)
            self.models.update((k, Worker(k)) for k in (
                "kokoro_native", "chatterbox_native", "codec_cpp", "zonos3", "moshi_native"))

    with patch.object(tts_worker, "Engine", FixtureEngine):
        sys.argv = ["tts_worker.py", "--mode", "reader", "--socket", str(root / "tts.sock"), "--assets", str(root)]
        tts_worker.main()


class WorkerLifecycle(unittest.TestCase):
    def test_sigterm_reaps_all_native_workers_and_removes_socket(self):
        with tempfile.TemporaryDirectory(prefix="sound-worker-test-") as temp:
            root = Path(temp)
            process = subprocess.Popen([sys.executable, "-B", __file__, "--serve-fixture", temp],
                                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            try:
                assert process.stdout
                if not select.select([process.stdout], [], [], 5)[0]:
                    self.fail("reader did not signal readiness")
                self.assertIn("SOUND_TTS_WORKER_READY", process.stdout.readline())
                process.terminate()
                output, _ = process.communicate(timeout=8)
                self.assertEqual(process.returncode, 0, output)
                self.assertFalse((root / "tts.sock").exists())
                files = sorted(root.glob("*.pid"))
                self.assertEqual(len(files), 5)
                for f in files:
                    self.assertTrue(f.with_suffix(".closed").exists(), f.name)
                    with self.assertRaises(ProcessLookupError):
                        os.kill(int(f.read_text()), 0)
            finally:
                if process.poll() is None:
                    process.kill()
                process.communicate()
                for f in root.glob("*.pid"):
                    if not f.with_suffix(".closed").exists():
                        try:
                            os.kill(int(f.read_text()), 15)
                        except ProcessLookupError:
                            pass

    def test_preview_recovers_from_build_and_open_failures(self):
        @dataclass
        class Design:
            name: str

        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            engine = object.__new__(scylla_tts_worker.ScyllaEngine)
            engine.preview_dir = root / "preview"
            engine.preview_dir.mkdir()
            existing = engine.preview_dir / "blend"
            existing.mkdir()
            (existing / "keep").write_text("user-owned")
            engine.bundle = root / "source"
            engine.bundle.mkdir()
            engine._owned_blend = engine._blend_key = engine._blend_runtime = None
            engine.library = None
            engine.threads = 1
            phase = "build"
            class Runtime:
                def __init__(self, *_args, **_kwargs):
                    if phase == "open":
                        raise RuntimeError("open failed")
                def render_records(self, *_args, **_kwargs):
                    return "rendered"
                def close(self):
                    pass

            def build(_source, path, _designs):
                path.mkdir()
                (path / "manifest.json").write_text("{}")
                if phase == "build":
                    raise RuntimeError("build failed")

            blend = SimpleNamespace(AXES=("weight",), parents_of=lambda _: ("a", "b"),
                                    parent_weights=lambda *_: (.4, .6), build_bundle=build)
            native = SimpleNamespace(NativeRuntime=Runtime, load_library=lambda *_: None)
            style = SimpleNamespace(delivery=lambda: {})
            with patch.dict(sys.modules, {"scyllasband": SimpleNamespace(),
                                          "scyllasband.voice_blend": blend, "scyllasband.native": native}), \
                 patch.object(scylla_tts_worker.shutil, "disk_usage", return_value=SimpleNamespace(free=10**12)):
                def render():
                    return engine._v4_render(Design("test"), "en", "hello", 5, 4, 1, style, 0)
                for phase in ("build", "open"):
                    with self.assertRaisesRegex(RuntimeError, phase + " failed"):
                        render()
                    self.assertEqual(list(engine.preview_dir.iterdir()), [existing])
                phase = "success"
                self.assertEqual(render(), "rendered")
                owned = engine._owned_blend
                self.assertEqual(render(), "rendered")
                self.assertEqual(engine._owned_blend, owned)
                engine._close_blend()
                self.assertEqual((existing / "keep").read_text(), "user-owned")
                self.assertEqual(list(engine.preview_dir.iterdir()), [existing])


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--serve-fixture":
        serve_fixture(Path(sys.argv[2]))
    else:
        unittest.main()
