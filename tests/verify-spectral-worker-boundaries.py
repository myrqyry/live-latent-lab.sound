#!/usr/bin/env python3
"""Verify full-length private vocal requests over the real Unix socket.

Run against an explicitly configured spectral worker with a compatible
Dandy bank: python3 tests/verify-spectral-worker-boundaries.py SOCKET
This test does not start, stop or reconfigure the worker or OBS.
"""
import argparse
import http.client
import io
import json
import socket
import time
import wave


class UnixHTTP(http.client.HTTPConnection):
    def __init__(self, path):
        super().__init__("localhost", timeout=40)
        self.path = path

    def connect(self):
        self.sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.sock.settimeout(self.timeout)
        self.sock.connect(self.path)


def request(path, score):
    conn = UnixHTTP(path)
    started = time.monotonic()
    try:
        conn.request("POST", "/v1/audio/speech", json.dumps({
            "model": "spectral_vocal",
            "voice": "default",
            "input": score,
            "response_format": "wav",
        }), {"Content-Type": "application/json"})
        response = conn.getresponse()
        # Refuse unbounded replies even from a misconfigured local worker.
        body = response.read(2880045)
        assert len(body) <= 2880044, "response exceeded score limit"
        return response.status, body, time.monotonic() - started
    finally:
        conn.close()


def check_wav(body, frames):
    with wave.open(io.BytesIO(body), "rb") as wav:
        assert (wav.getframerate(), wav.getnchannels(), wav.getsampwidth(),
                wav.getnframes()) == (48000, 1, 2, frames)
        pcm = wav.readframes(frames)
        assert len(pcm) == 2 * frames
        return pcm


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("socket")
    args = parser.parse_args()
    score = " ".join(["AA:4500:130.81:261.63 REST:500"] * 6)
    status, body, elapsed = request(args.socket, score)
    assert status == 200, f"valid 30-second score returned HTTP {status}"
    pcm = check_wav(body, 1440000)
    for i in range(6):
        start = 2 * i * 240000
        assert any(pcm[start:start + 432000]), f"silent note {i}"
        assert not any(pcm[start + 432000:start + 480000]), f"nonzero rest {i}"
    print(f"SPECTRAL_LONG_SCORE_PASS frames=1440000 bytes={len(body)} wall_seconds={elapsed:.3f}")
    for invalid in (score + " REST:10", "AA:5001:196", "AA:200:601", "AA:100:NaN"):
        status, _, _ = request(args.socket, invalid)
        assert status == 400, f"invalid score returned HTTP {status}"
    status, body, _ = request(args.socket, "AA:200:196")
    assert status == 200 and any(check_wav(body, 9600))
    print("SPECTRAL_BOUNDS_RECOVERY_PASS=1")


if __name__ == "__main__":
    main()
