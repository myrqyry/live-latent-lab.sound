import argparse,subprocess,numpy as np,librosa,soundfile as sf
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--probe',type=Path,required=True);p.add_argument('--speech',type=Path,required=True);a=p.parse_args()
x,sr=sf.read(str(a.speech),dtype='float32');assert sr==16000 and x.ndim==1
basis=librosa.filters.mel(sr=16000,n_fft=1024,n_mels=128,fmin=30,fmax=8000,htk=True).astype(np.float32)
for n in (7680,19200):
 audio=np.resize(x,n).astype(np.float32);frames=np.lib.stride_tricks.sliding_window_view(np.pad(audio,(512,512),mode='reflect'),1024)[::160];mag=np.abs(np.fft.rfft(frames*np.hanning(1025)[:-1],axis=1)).astype(np.float32);ref=np.log(np.maximum(basis@mag.T,1e-5));ref=np.pad(ref,((0,0),(0,(-ref.shape[-1])%32)),mode='reflect');raw=subprocess.check_output([str(a.probe),str(n)],input=audio.tobytes());actual=np.frombuffer(raw,np.float32).reshape(ref.shape);err=float(np.max(np.abs(actual-ref)));print('RVC_NATIVE_MEL',n,'max_abs',err);assert err<.002 and np.isfinite(actual).all()
