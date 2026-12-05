#!/usr/bin/python3
"""Qualification only: forward the actual native RVS1 protocol and delay one valid reply."""
import os
import socket
import struct
import subprocess
import sys
import time

def read_exact(sock, n):
    b = bytearray()
    while len(b) < n:
        part = sock.recv(n - len(b))
        if not part:
            raise EOFError
        b.extend(part)
    return b

worker = os.environ["RVC_LATE_NATIVE_WORKER"]
assert os.path.isabs(worker)
host = socket.socket(fileno=0)
peer, child = socket.socketpair()
proc = subprocess.Popen([worker, sys.argv[1]], stdin=child,
                        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
child.close()
resets = converts = 0
try:
    while True:
        request = read_exact(host, 20)
        magic, seq, command, frames, setting = struct.unpack("<IIIIi", request)
        assert magic == 0x52565331 and frames in (0, 2400)
        audio = read_exact(host, frames * 4)
        start = time.monotonic()
        peer.sendall(request + audio)
        reply = read_exact(peer, 16)
        m, s, status, count = struct.unpack("<IIII", reply)
        assert (m, s, status) == (magic, seq, 0) and count == (6000 if command == 1 else 0)
        pcm = read_exact(peer, count * 4)
        if command == 2:
            resets += 1
            converts = 0
        elif command == 1:
            converts += 1
            if resets == 1 and os.environ.get("RVC_PRESSURE_PROXY") == "1":
                time.sleep(max(0., .125 - (time.monotonic() - start)))
            elif resets == 1 and converts == 2:
                time.sleep(max(0., .275 - (time.monotonic() - start)))
        host.sendall(reply + pcm)
except (EOFError, BrokenPipeError, ConnectionResetError):
    pass
finally:
    peer.close()
    host.close()
    try:
        proc.wait(timeout=1)
    except subprocess.TimeoutExpired:
        proc.terminate()
        try:
            proc.wait(timeout=1)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait()
