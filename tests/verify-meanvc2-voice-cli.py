#!/usr/bin/env python3
"""Check portable MeanVC2 path admission without loading any model."""
import importlib.util
import os
from pathlib import Path
import tempfile
from unittest.mock import patch

root = Path(__file__).resolve().parent.parent
spec = importlib.util.spec_from_file_location("sound_voice", root / "tools/sound-voice.py")
voice = importlib.util.module_from_spec(spec)
spec.loader.exec_module(voice)

with tempfile.TemporaryDirectory() as work:
    base = Path(work)
    files = {key: str(base / name) for key, name in (
        ("AUDIOCPP_LIBRARY", "libaudiocpp.so"),
        ("MEANVC2_GGUF", "model.gguf"),
        ("MEANVC2_SOURCE_WAV", "source.wav"),
        ("MEANVC2_REFERENCE_WAV", "reference.wav"),
    )}
    for path in files.values():
        Path(path).touch()
    (base / "include").mkdir()
    (base / "include/audiocpp.h").touch()
    env = {"AUDIOCPP_ROOT": str(base), **files}
    with patch.dict(os.environ, env, clear=True), patch.object(voice, "gpu_info", return_value={"available": False}), patch.object(voice.shutil, "which", return_value="/fixture/tool"):
        status = voice.inspect({}, base / "no-profile.json")
        assert status["backends"]["meanvc2-live"]["status"] == "testable"
        with patch.object(voice.subprocess, "call", return_value=0) as invoke:
            assert voice.verify({}, base / "no-profile.json", "meanvc2-live", None) == 0
            for key, path in env.items():
                assert invoke.call_args.kwargs["env"][key] == path
        Path(files["MEANVC2_REFERENCE_WAV"]).unlink()
        assert voice.inspect({}, base / "no-profile.json")["backends"]["meanvc2-live"]["status"] == "missing_requirements"
print("MEANVC2_VOICE_CLI_PATHS_PASS=1")
