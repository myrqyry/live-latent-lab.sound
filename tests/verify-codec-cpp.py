#!/usr/bin/env python3
"""Isolated real-model codec.cpp release qualification; never starts OBS services."""
import argparse
import array
import hashlib
import io
import json
import math
import os
import re
from pathlib import Path
import secrets
import socket
import statistics
import struct
import subprocess
import time
import urllib.error
import urllib.request
import wave

MODELS = {
    "Soprano-1.1-80M.Q8_0.gguf": (84921376, "f1f9d481563744b38514572254cff945c672ccdb76b755d36d4cb7239d1594a4"),
    "codec-Q8_0.gguf": (32696448, "639cd5d9b5813649fbdae49009064761e3cd1bb04c628eba7593f26d901c8ec1"),
}
TEXT = "The birch canoe slid on the smooth planks."

def verify_models(root):
    for name, (size, digest) in MODELS.items():
        path = root / name
        if path.stat().st_size != size:
            raise ValueError(f"Incorrect model size: {name}")
        with path.open("rb") as stream:
            if hashlib.file_digest(stream, "sha256").hexdigest() != digest:
                raise ValueError(f"Incorrect model hash: {name}")

def pcm_metrics(blob):
    if len(blob)>2_000_000:
        raise ValueError("Oversized speech body")
    # The streaming server writes RIFF/data sizes as UINT32_MAX. Accept
    # only its exact PCM header layout and a complete bounded HTTP body.
    if len(blob)>=44 and blob[:8]==b"RIFF"+b"\xff"*4 and blob[8:16]==b"WAVEfmt " and blob[36:44]==b"data"+b"\xff"*4:
        if len(blob)>2_000_000 or (len(blob)-44)%2 or struct.unpack_from("<I",blob,16)[0]!=16:
            raise ValueError("Invalid streaming PCM body")
        data=bytearray(blob)
        struct.pack_into("<I",data,4,len(data)-8)
        struct.pack_into("<I",data,40,len(data)-44)
        blob=bytes(data)
    with wave.open(io.BytesIO(blob)) as f:
        rate, channels, width, frames = f.getframerate(), f.getnchannels(), f.getsampwidth(), f.getnframes()
        if rate not in (24000, 32000) or channels != 1 or width != 2 or not rate // 2 <= frames <= rate * 30:
            raise ValueError(f"Invalid speech audio format: rate={rate} channels={channels} width={width} frames={frames} bytes={len(blob)} header={blob[:44].hex()}")
        pcm = array.array("h", f.readframes(frames))
    if len(pcm) != frames:
        raise ValueError("Truncated audio")
    rms = math.sqrt(sum(x*x for x in pcm) / len(pcm)) / 32768
    if not .001 <= rms <= 1:
        raise ValueError("Silent or invalid speech")
    return {"sample_rate": rate, "seconds": frames/rate, "rms": rms,
            "sha256": hashlib.sha256(blob).hexdigest()}

def run(root, kind, logs):
    binary = root / kind / f"codec-v0.1.0-bin-linux-x64-{kind}" / "bin" / "tts-server"
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
    key = secrets.token_hex(32)
    url = f"http://127.0.0.1:{port}"
    headers = {"Authorization": "Bearer " + key, "Content-Type": "application/json"}
    # Bypass proxy variables for local requests.
    opener = urllib.request.build_opener(urllib.request.ProxyHandler({}))
    def request(path, payload=None, timeout=30):
        data = None if payload is None else json.dumps(payload).encode()
        req = urllib.request.Request(url + path, data=data, headers=headers)
        try:
            with opener.open(req, timeout=timeout) as res:
                return res.read(2_000_001)
        except urllib.error.HTTPError as exc:
            if path!="/health": print("HTTP",exc.code,exc.read(4096).decode(errors="replace"),flush=True)
            raise
    args = [str(binary), "--backbone", str(root/"models"/"Soprano-1.1-80M.Q8_0.gguf"),
            "--model", str(root/"models"/"codec-Q8_0.gguf"),
            "--host", "127.0.0.1", "--port", str(port), "--api-key", key,
            "--model-id", "soprano", "--n-threads", "4", "--parallel", "1", "--max-frames", "512", "--seed", "42"]
    if kind == "vulkan":
        args.append("--gpu")
    started = time.monotonic()
    log = logs / (kind+".server.log")
    env = os.environ.copy()
    if kind == "vulkan":
        env["GGML_VK_VISIBLE_DEVICES"] = "0"
    with log.open("w") as output:
        child = subprocess.Popen(args, env=env, stdin=subprocess.DEVNULL, stdout=output, stderr=subprocess.STDOUT)
        try:
            while True:
                if child.poll() is not None:
                    raise RuntimeError(f"Server exited: {child.returncode}; {log}")
                if time.monotonic()-started > 40:
                    raise RuntimeError("Server readiness timeout")
                try:
                    request("/health", timeout=.5)
                    break
                except (OSError, urllib.error.URLError):
                    time.sleep(.05)
            startup = time.monotonic()-started
            # Ensure access is authenticated before sending any speech.
            try:
                with opener.open(url+"/v1/audio/voices", timeout=2):
                    raise RuntimeError("Unauthenticated API access accepted")
            except urllib.error.HTTPError as exc:
                if exc.code not in (401,403):
                    raise
            results = []
            for _ in range(6):
                begin = time.monotonic()
                blob = request("/v1/audio/speech", {"model": "soprano", "input": TEXT,
                    "response_format": "wav", "seed": 42})
                elapsed = time.monotonic()-begin
                metrics = pcm_metrics(blob)
                metrics["wall_seconds"] = elapsed
                metrics["rtf"] = elapsed / metrics["seconds"]
                results.append(metrics)
                print(kind, json.dumps(metrics), flush=True)
            # Different input must produce different valid audio on the same process.
            other = pcm_metrics(request("/v1/audio/speech", {"model": "soprano",
                "input": "Hello from Live Latent Lab Sound.",
                "response_format": "wav", "seed": 42}))
            if other["sha256"] == results[-1]["sha256"]:
                raise RuntimeError("Different request produced identical WAV")
            report = {"backend": kind, "startup_seconds": startup, "first": results[0],
                      "warm_median_seconds": statistics.median(r["wall_seconds"] for r in results[1:]),
                      "warm_median_rtf": statistics.median(r["rtf"] for r in results[1:]),
                      "samples": results, "different_input": other}
        finally:
            if child.poll() is None:
                child.terminate()
                try:
                    child.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    child.kill()
                    child.wait()
    if kind == "vulkan":
        evidence = log.read_text(errors="replace")
        if "using device Vulkan0 (NVIDIA GeForce RTX 2070 SUPER)" not in evidence:
            raise RuntimeError("NVIDIA Vulkan execution not confirmed")
    return report

def run_dac(root, kind, logs, speech):
    model = root/"models"/"ibm-research--DAC.speech-Q4_K_M.gguf"
    with model.open("rb") as stream:
        if model.stat().st_size != 50022144 or hashlib.file_digest(stream,"sha256").hexdigest() != "e0244c77ac6373a76789c6c9d45f8d530913cdf1b1438a2cb6255f8f61750372":
            raise ValueError("Incorrect DAC model")
    # Require the same qualified mono 24 kHz input for both backends.
    source = pcm_metrics(speech.read_bytes())
    if source["sample_rate"] != 24000:
        raise ValueError("DAC input must be 24 kHz")
    binary = root/kind/f"codec-v0.1.0-bin-linux-x64-{kind}"/"bin"/"codec-cli"
    destination = logs/f"dac-{kind}.wav"
    log = logs/f"dac-{kind}.log"
    args = [str(binary), "e2e", "--model", str(model), "--in", str(speech),
            "--out", str(destination), "--threads", "4", "--repeat", "4"]
    env = os.environ.copy()
    if kind == "vulkan":
        env["GGML_VK_VISIBLE_DEVICES"] = "0"
        args += ["--use-gpu"]
    if destination.exists():
        destination.unlink()
    with log.open("w") as output:
        subprocess.run(args, env=env, stdout=output, stderr=subprocess.STDOUT,
                       check=True, timeout=60)
    evidence = log.read_text(errors="replace")
    if kind == "vulkan" and ("0 = NVIDIA GeForce RTX 2070 SUPER" not in evidence
                             or "Found 1 Vulkan device" not in evidence):
        raise RuntimeError("NVIDIA-only Vulkan device selection not established")
    samples = [(float(a),float(b)) for a,b in re.findall(
        r"iter \d+: encode_ms=([\d.]+) decode_ms=([\d.]+)",evidence)]
    tokens = re.search(r"encoded: n_frames=(\d+) n_q=(\d+) n_tokens=(\d+)",evidence)
    result = pcm_metrics(destination.read_bytes())
    if len(samples)!=4 or not tokens or result["sample_rate"] != 24000 or abs(result["seconds"]-source["seconds"]) > .1:
        raise RuntimeError("Invalid DAC reconstruction or timings")
    frames,n_q,count = map(int,tokens.groups())
    if frames<=0 or n_q<=0 or count!=frames*n_q:
        raise RuntimeError("Invalid DAC token metadata")
    total = [a+b for a,b in samples]
    report = {"backend":kind,"input":source,"output":result,
              "frames":frames,"codebooks":n_q,"tokens":count,
              "first_ms":total[0],"warm_median_ms":statistics.median(total[1:]),
              "samples_ms":samples}
    print("CODEC_CPP_DAC",json.dumps(report),flush=True)
    return report

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("--backend", choices=["cpu", "vulkan", "both"], default="cpu")
    parser.add_argument("--dac-input",type=Path,help="Optional local 24 kHz mono PCM speech WAV for DAC qualification")
    args = parser.parse_args()
    root = args.root.resolve()
    verify_models(root/"models")
    logs = root/"resident"
    logs.mkdir(exist_ok=True)
    kinds = ["cpu", "vulkan"] if args.backend=="both" else [args.backend]
    results = [run(root, kind, logs) for kind in kinds]
    (logs/"results.json").write_text(json.dumps(results, indent=2)+"\n")
    for result in results:
        print("CODEC_CPP_RESIDENT", result["backend"], "startup", result["startup_seconds"],
              "warm_median", result["warm_median_seconds"], "rtf", result["warm_median_rtf"])
    if args.dac_input:
        dac = [run_dac(root,kind,logs,args.dac_input.resolve()) for kind in kinds]
        (logs/"dac-results.json").write_text(json.dumps(dac,indent=2)+"\n")
    print("CODEC_CPP_PASS=1")
