"""Resident, isolated codec.cpp v0.1.0 Soprano runtime (Linux).
The reader owns the child; no external service, shell or cloud fallback.
"""
import base64
import ctypes
import http.client
import io
import json
import os
from pathlib import Path
import secrets
import signal
import socket
import stat
import struct
import subprocess
import sys
import threading
import time
import wave

MAX_AUDIO = 2_000_000

def normalize_wav(blob, rate=24000, max_audio=MAX_AUDIO):
    # v0.1.0 streaming response uses sentinel lengths; normalize only the
    # exact documented mono PCM header and bounded, complete HTTP body.
    if not 44 <= len(blob) <= max_audio:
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
            if (f.getframerate(),f.getnchannels(),f.getsampwidth())!=(rate,1,2):
                raise RuntimeError("Unexpected codec PCM format")
            frames=f.getnframes()
            pcm=f.readframes(frames)
            if not 0<frames<=rate*40 or len(pcm)!=frames*2 or not any(pcm):
                raise RuntimeError("Empty or invalid codec PCM")
        # Repack canonical WAV for OBS, independent of streaming headers.
        out=io.BytesIO()
        with wave.open(out,"wb") as f:
            f.setnchannels(1);f.setsampwidth(2);f.setframerate(rate);f.writeframes(pcm)
        return out.getvalue()
    except (wave.Error,EOFError) as exc:
        raise RuntimeError("Invalid codec WAV") from exc

class ResidentServer:
    max_audio = MAX_AUDIO

    def prepare(self):
        self.child=None
        self.reader=None
        self.gpu_seen=threading.Event()
        with socket.socket() as sock:
            sock.bind(("127.0.0.1",0))
            self.port=sock.getsockname()[1]
        self.key=secrets.token_hex(32)

    def launch(self, args, env):
        self.child=subprocess.Popen([sys.executable,str(Path(__file__).resolve()),
            "--child",str(os.getpid()),*args],env=env,stdin=subprocess.DEVNULL,
            stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
        self.reader=threading.Thread(target=self._drain,daemon=True)
        self.reader.start()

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
            if expected is not None and not 0<=expected<=self.max_audio:
                raise RuntimeError("Codec response too large")
            # An EOF-delimited streaming WAV cannot distinguish successful
            # completion from abrupt truncation. Require HTTP framing.
            if path in ("/v1/audio/speech","/tts","/v2/generate") and expected is None and not response.chunked:
                raise RuntimeError("Unframed codec audio")
            body=response.read(self.max_audio+1)
            if len(body)>self.max_audio or (expected is not None and len(body)!=expected):
                raise RuntimeError("Codec response incomplete or too large")
            return body
        except (OSError,http.client.HTTPException) as exc:
            raise RuntimeError("Codec transport failed") from exc
        finally:connection.close()

    def close(self):
        child=self.child
        if child is not None:
            if child.poll() is None:
                child.terminate()
                try:child.wait(timeout=3)
                except subprocess.TimeoutExpired:child.kill();child.wait()
            if self.reader is not None:self.reader.join(timeout=2)
            if child.stdout:child.stdout.close()

class Worker(ResidentServer):
    def __init__(self, binary, backbone, model, device):
        self.prepare()
        self.device=device
        if device not in ("cpu","vulkan") or sys.platform!="linux":
            raise ValueError("Unsupported codec runtime")
        binary,backbone,model=(Path(p).resolve(strict=True) for p in (binary,backbone,model))
        if not os.access(binary,os.X_OK) or not all(p.is_file() and p.suffix==".gguf" for p in (backbone,model)):
            raise ValueError("Codec server and two local GGUF files required")
        # The service binds loopback only; every request carries a random key.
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
            self.launch(args,env)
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

    def synthesize(self,voice,text,options):
        if voice!="default" or not isinstance(text,str) or not text.strip() or "\x00" in text or len(text.encode())>160:
            raise ValueError("Soprano requires built-in voice and 1–160 bytes of text")
        return normalize_wav(self._request("/v1/audio/speech",{
            "model":"soprano","input":text,"response_format":"wav",**options}))


class ZonosWorker(ResidentServer):
    """Same resident transport and parent-death ownership as Soprano."""
    max_audio = 3_600_000

    def __init__(self, binary, backbone, mmproj):
        self.prepare()
        if sys.platform!="linux":raise ValueError("Unsupported local runtime")
        binary,backbone,mmproj=(Path(p).resolve(strict=True) for p in (binary,backbone,mmproj))
        if not binary.is_file() or not os.access(binary,os.X_OK) or not all(p.is_file() and p.suffix==".gguf" for p in (backbone,mmproj)):
            raise ValueError("llama-server and two local GGUF files required")
        env={k:v for k,v in os.environ.items() if not k.startswith("LLAMA_ARG_") and k not in ("LD_PRELOAD","LD_AUDIT","LD_LIBRARY_PATH")}
        env["LD_LIBRARY_PATH"]=str(binary.parent)+":/usr/local/cuda/lib64"
        env["HF_HUB_OFFLINE"]="1"
        args=[str(binary),"-m",str(backbone),"-mm",str(mmproj),"--device","CUDA0","-ngl","99","-c","1024","-np","1",
              "--host","127.0.0.1","--port",str(self.port),"--api-key",self.key,"--no-webui"]
        try:
            self.launch(args,env)
            deadline=time.monotonic()+30
            while time.monotonic()<deadline:
                if self.child.poll() is not None:raise RuntimeError("Zonos process exited")
                try:
                    self._request("/health",timeout=.5)
                    props=json.loads(self._request("/props",timeout=2))
                    voices=props.get("voices")
                    if isinstance(voices,list) and len(voices)==27 and all(isinstance(v,str) for v in voices) and "Savannah_en-American_F_1" in voices:break
                except (OSError,ValueError,RuntimeError):pass
                time.sleep(.05)
            else:raise RuntimeError("Zonos readiness or voice catalog failed")
            self.voices=frozenset(voices)
            print("SOUND_ZONOS3_READY",flush=True)
        except Exception:
            self.close();raise

    def _drain(self):
        # Native logs may contain text and reference metadata. Discard them.
        for _ in iter(lambda:self.child.stdout.read(4096),b""):pass

    @staticmethod
    def reference(path):
        if not path:return None
        if not Path(path).is_absolute() or Path(path).suffix.lower()!=".wav":raise ValueError("Local WAV reference required")
        try:
            fd=os.open(path,os.O_RDONLY|os.O_CLOEXEC|os.O_NOFOLLOW|os.O_NONBLOCK)
            with os.fdopen(fd,"rb") as f:
                info=os.fstat(f.fileno())
                if not stat.S_ISREG(info.st_mode) or not 44<=info.st_size<=12_000_000:raise ValueError("Invalid reference size or type")
                blob=f.read(12_000_001)
            if len(blob)!=info.st_size:raise ValueError("Reference changed during read")
            with wave.open(io.BytesIO(blob)) as f:
                rate=f.getframerate();frames=f.getnframes()
                if not 8000<=rate<=48000 or f.getnchannels() not in (1,2) or f.getsampwidth()!=2 or not rate<=frames<=rate*60:raise ValueError("Reference must be 1–60 seconds of PCM16 WAV")
                channels=f.getnchannels();pcm=f.readframes(frames)
                if len(pcm)!=frames*channels*2:raise ValueError("Truncated reference")
            canonical=io.BytesIO()
            with wave.open(canonical,"wb") as f:
                f.setnchannels(channels);f.setsampwidth(2);f.setframerate(rate);f.writeframes(pcm)
            return base64.b64encode(canonical.getvalue()).decode("ascii")
        except (OSError,wave.Error,EOFError) as exc:raise ValueError("Invalid local WAV reference") from exc

    def payload(self,voice,text,options):
        if voice not in self.voices or not isinstance(text,str) or not text.strip() or "\x00" in text or len(text.encode())>160:
            raise ValueError("Invalid Zonos voice or text")
        opts=dict(options)
        # Installed llama.cpp configurations remain usable during migration,
        # but must never pretend to honor native-only steering.
        if opts.pop('phrase_spans',[]):raise ValueError("Phrase steering requires the native Zonos runtime")
        opts.pop('phrase_style',None)
        from native_zonos3 import STEERING
        for name in STEERING:
            if opts.pop(name,0)!=0:raise ValueError("Native Zonos steering requires the native runtime")
        ref=self.reference(opts.pop("reference_path"));lang=opts.pop("language")
        if lang not in ('auto','en','fr','de','es','it','pt','ja','zh'):raise ValueError("Native Zonos language requires the native runtime")
        body={"input":text,"n_predict":480,**opts}
        if lang!="auto":body["lang"]=lang
        if ref:body["speaker_ref_b64"]=ref
        else:body["voice"]=voice
        return body

    def synthesize(self,voice,text,options):
        body=self.payload(voice,text,options)
        return normalize_wav(self._request("/tts",{**body,"response_format":"wav","stream":False},timeout=35),44100,self.max_audio)

    def stream(self,voice,text,options):
        body=self.payload(voice,text,options)
        if self.child is None or self.child.poll() is not None:raise RuntimeError("Zonos process unavailable")
        conn=http.client.HTTPConnection("127.0.0.1",self.port,timeout=35)
        try:
            conn.request("POST","/tts",json.dumps({**body,"response_format":"pcm16","stream":True}),
                         {"Authorization":"Bearer "+self.key,"Content-Type":"application/json"})
            response=conn.getresponse()
            if response.status!=200 or not response.chunked or response.getheader("Content-Type")!="audio/pcm;rate=44100;encoding=signed-int;bits=16":
                raise RuntimeError("Invalid Zonos stream response")
            total=0;carry=b"";audible=False;deadline=time.monotonic()+35
            while True:
                block=response.read1(32768)
                if not block:break
                total+=len(block)
                if total>44100*2*40 or time.monotonic()>deadline:raise RuntimeError("Zonos stream exceeded bound")
                block=carry+block;end=len(block)&~1;carry=block[end:];block=block[:end]
                if block:
                    audible=audible or any(block)
                    yield block
            if carry or not total or not audible:raise RuntimeError("Invalid or silent Zonos stream")
        except (OSError,http.client.HTTPException) as exc:raise RuntimeError("Zonos streaming transport failed") from exc
        finally:conn.close()


if __name__=="__main__":
    # Set parent-death signal in a fresh helper, not preexec_fn in a threaded
    # process; the check closes the race between spawn and prctl.
    if len(sys.argv)<4 or sys.argv[1]!="--child":sys.exit(2)
    parent=int(sys.argv[2])
    if ctypes.CDLL(None,use_errno=True).prctl(1,signal.SIGKILL,0,0,0)!=0 or os.getppid()!=parent:
        sys.exit(3)
    os.execv(sys.argv[3],sys.argv[3:])
