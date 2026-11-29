"""Resident, isolated codec.cpp v0.1.0 Soprano runtime (Linux).
The reader owns the child; no external service, shell or cloud fallback.
"""
import ctypes
import http.client
import io
import json
import os
from pathlib import Path
import secrets
import signal
import socket
import struct
import subprocess
import sys
import threading
import time
import wave

MAX_AUDIO = 2_000_000

def normalize_wav(blob):
    # v0.1.0 streaming response uses sentinel lengths; normalize only the
    # exact documented mono PCM header and bounded, complete HTTP body.
    if not 44 <= len(blob) <= MAX_AUDIO:
        raise RuntimeError("Invalid codec audio size")
    if blob[:8]==b"RIFF"+b"\xff"*4 and blob[8:16]==b"WAVEfmt " and blob[36:44]==b"data"+b"\xff"*4:
        if (len(blob)-44)%2 or struct.unpack_from("<I",blob,16)[0]!=16:
            raise RuntimeError("Invalid streaming PCM")
        data=bytearray(blob)
        struct.pack_into("<I",data,4,len(data)-8)
        struct.pack_into("<I",data,40,len(data)-44)
        blob=bytes(data)
    if blob[:4]!=b"RIFF" or struct.unpack_from("<I",blob,4)[0]!=len(blob)-8:
        raise RuntimeError("Invalid WAV length")
    try:
        with wave.open(io.BytesIO(blob)) as f:
            if (f.getframerate(),f.getnchannels(),f.getsampwidth())!=(24000,1,2):
                raise RuntimeError("Unexpected codec PCM format")
            frames=f.getnframes()
            pcm=f.readframes(frames)
            if not 0<frames<=24000*40 or len(pcm)!=frames*2 or not any(pcm):
                raise RuntimeError("Empty or invalid codec PCM")
        # Repack canonical WAV for OBS, independent of streaming headers.
        out=io.BytesIO()
        with wave.open(out,"wb") as f:
            f.setnchannels(1);f.setsampwidth(2);f.setframerate(24000);f.writeframes(pcm)
        return out.getvalue()
    except (wave.Error,EOFError) as exc:
        raise RuntimeError("Invalid codec WAV") from exc

class Worker:
    def __init__(self, binary, backbone, model, device):
        self.child=None
        self.reader=None
        self.gpu_seen=threading.Event()
        self.device=device
        if device not in ("cpu","vulkan") or sys.platform!="linux":
            raise ValueError("Unsupported codec runtime")
        binary,backbone,model=(Path(p).resolve(strict=True) for p in (binary,backbone,model))
        if not os.access(binary,os.X_OK) or not all(p.is_file() and p.suffix==".gguf" for p in (backbone,model)):
            raise ValueError("Codec server and two local GGUF files required")
        # The service binds loopback only; every request carries a random key.
        with socket.socket() as sock:
            sock.bind(("127.0.0.1",0))
            self.port=sock.getsockname()[1]
        self.key=secrets.token_hex(32)
        args=[str(binary),"--backbone",str(backbone),"--model",str(model),
              "--host","127.0.0.1","--port",str(self.port),"--api-key",self.key,
              "--model-id","soprano","--n-threads","4","--parallel","1",
              "--max-frames","512","--seed","42"]
        if device=="vulkan":args.append("--gpu")
        env=os.environ.copy()
        # Prevent a host LD_LIBRARY_PATH from substituting another GGML ABI.
        env.pop("LD_PRELOAD",None)
        env["LD_LIBRARY_PATH"]=str(binary.parent.parent/"lib")
        if device=="cpu":env["GGML_DISABLE_VULKAN"]="1"
        else:env.pop("GGML_DISABLE_VULKAN",None)
        try:
            self.child=subprocess.Popen([sys.executable,str(Path(__file__).resolve()),
                "--child",str(os.getpid()),*args],env=env,stdin=subprocess.DEVNULL,
                stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
            self.reader=threading.Thread(target=self._drain,daemon=True)
            self.reader.start()
            deadline=time.monotonic()+30
            while time.monotonic()<deadline:
                if self.child.poll() is not None:raise RuntimeError("Codec process exited")
                try:
                    self._request("/health",timeout=.5)
                    if device=="cpu" or self.gpu_seen.is_set():break
                except (OSError,http.client.HTTPException,RuntimeError):pass
                time.sleep(.05)
            else:raise RuntimeError("Codec readiness or Vulkan selection failed")
            # Verify the key actually belongs to our server, not a competing
            # service on the selected loopback port.
            self._request("/v1/audio/voices",timeout=2)
            print("SOUND_CODEC_CPP_READY",device,flush=True)
        except Exception:
            self.close()
            raise

    def _drain(self):
        # Never store native logs (they may include synthesized text).
        for line in iter(lambda:self.child.stdout.readline(4096),b""):
            if b"llama_prepare_model_devices: using device Vulkan" in line:
                self.gpu_seen.set()

    def _request(self,path,payload=None,timeout=25):
        if self.child is None or self.child.poll() is not None:
            raise RuntimeError("Codec process unavailable")
        connection=http.client.HTTPConnection("127.0.0.1",self.port,timeout=timeout)
        try:
            connection.request("GET" if payload is None else "POST",path,
                None if payload is None else json.dumps(payload),
                {"Authorization":"Bearer "+self.key,"Content-Type":"application/json"})
            response=connection.getresponse()
            if response.status!=200:raise RuntimeError("Codec request failed")
            expected=response.length
            if expected is not None and not 0<=expected<=MAX_AUDIO:
                raise RuntimeError("Codec response too large")
            # An EOF-delimited streaming WAV cannot distinguish successful
            # completion from abrupt truncation. Require HTTP framing.
            if path=="/v1/audio/speech" and expected is None and not response.chunked:
                raise RuntimeError("Unframed codec audio")
            body=response.read(MAX_AUDIO+1)
            if len(body)>MAX_AUDIO or (expected is not None and len(body)!=expected):
                raise RuntimeError("Codec response incomplete or too large")
            return body
        except (OSError,http.client.HTTPException) as exc:
            raise RuntimeError("Codec transport failed") from exc
        finally:connection.close()

    def synthesize(self,voice,text,options):
        if voice!="default" or not isinstance(text,str) or not text.strip() or "\x00" in text or len(text.encode())>160:
            raise ValueError("Soprano requires built-in voice and 1–160 bytes of text")
        return normalize_wav(self._request("/v1/audio/speech",{
            "model":"soprano","input":text,"response_format":"wav",**options}))

    def close(self):
        child=self.child
        if child is not None:
            if child.poll() is None:
                child.terminate()
                try:child.wait(timeout=3)
                except subprocess.TimeoutExpired:child.kill();child.wait()
            if self.reader is not None:self.reader.join(timeout=2)
            if child.stdout:child.stdout.close()

if __name__=="__main__":
    # Set parent-death signal in a fresh helper, not preexec_fn in a threaded
    # process; the check closes the race between spawn and prctl.
    if len(sys.argv)<4 or sys.argv[1]!="--child":sys.exit(2)
    parent=int(sys.argv[2])
    if ctypes.CDLL(None,use_errno=True).prctl(1,signal.SIGKILL,0,0,0)!=0 or os.getppid()!=parent:
        sys.exit(3)
    os.execv(sys.argv[3],sys.argv[3:])
