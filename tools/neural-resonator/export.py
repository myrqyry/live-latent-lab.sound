#!/usr/bin/env python3
"""Export trusted upstream TorchScript models and qualify coefficient parity."""
import argparse
import hashlib
from pathlib import Path
import numpy as np
import torch
import onnx
import onnxruntime as ort

def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

def main():
    p=argparse.ArgumentParser()
    p.add_argument("pretrained",type=Path)
    p.add_argument("destination",type=Path)
    a=p.parse_args()
    enc=a.pretrained/"encoder.pt"
    fc=a.pretrained/"model_wrap.pt"
    assert sha(enc)=="6e6c5e3de409dd0bad94a3dcbc47b1f95b205d65ff74ee880fb7f5dfd33436fa"
    assert sha(fc)=="a5a7ffea16dcff3ff5cda80a15178a93c7995dcdbe6966b60d61e13c97a16910"
    a.destination.mkdir(parents=True,exist_ok=True)
    torch.set_num_threads(2)
    encoder=torch.jit.load(str(enc),map_location="cpu").eval()
    model=torch.jit.load(str(fc),map_location="cpu").eval()
    print("MODEL",model.n_parallel,model.n_biquads,model.initial_gain_scale,model.zeros_multiplier,model.poles_multiplier,flush=True)
    # Export the real-valued FC submodule; C++ decodes its 320 outputs
    # using the original analytic pole/zero equations. Complex ONNX is unnecessary.
    with torch.no_grad():
        x=torch.zeros((1,3,64,64))
        x[:,:,8:56,12:52]=1
        features=encoder(x)
        assert tuple(features.shape)==(1,1000)
        v=torch.cat((features,torch.full((1,7),.5)),1)
        raw=model.fc(v)
        assert raw.shape==(1,320)
        torch.onnx.export(encoder,x,str(a.destination/"encoder.onnx"),input_names=["shape"],output_names=["features"],opset_version=17)
        torch.onnx.export(model.fc,v,str(a.destination/"decoder.onnx"),input_names=["features_material"],output_names=["raw"],opset_version=17)
    so=ort.SessionOptions()
    so.intra_op_num_threads=2
    es=ort.InferenceSession(str(a.destination/"encoder.onnx"),so,providers=["CPUExecutionProvider"])
    ds=ort.InferenceSession(str(a.destination/"decoder.onnx"),so,providers=["CPUExecutionProvider"])
    for f in a.destination.glob("*.onnx"):
        onnx.checker.check_model(str(f))
        print(f.name,sha(f),flush=True)
    errors=[]
    for i in range(12):
        yy,xx=np.mgrid[:64,:64]
        mask=(((xx-32)/(10+i*1.5))**2+((yy-32)/(24-i*.7))**2<1).astype(np.float32)
        image=np.repeat(mask[None,None,:,:],3,axis=1)
        mat=np.array([[.25+i*.04,.75-i*.035,.5,.35+i*.02,.5,.4,.6]],np.float32)
        with torch.no_grad():
            v=torch.cat((encoder(torch.from_numpy(image)),torch.from_numpy(mat)),1)
            target=model(v).numpy()
        features=es.run(None,{"shape":image})[0]
        raw=ds.run(None,{"features_material":np.concatenate((features,mat),axis=1)})[0].reshape(1,32,2,5)
        gain=1/(1+np.exp(-raw[...,0]))*model.initial_gain_scale
        zr,zi=raw[...,1]*model.zeros_multiplier,raw[...,2]*model.zeros_multiplier
        pr,pi=raw[...,3]*model.poles_multiplier,raw[...,4]*model.poles_multiplier
        mag=np.sqrt(pr**2+pi**2)
        scale=np.tanh(mag)/np.maximum(mag,1e-20)
        pr*=scale; pi*=scale
        actual=np.stack((gain,-2*gain*zr,gain*(zr*zr+zi*zi),np.ones_like(gain),-2*pr,pr*pr+pi*pi),axis=-1)
        error=float(np.max(np.abs(actual-target)))
        assert np.isfinite(actual).all() and error<2e-5,error
        errors.append(error)
    print("PARITY_PASS",len(errors),"max_abs_error",max(errors))
    (a.destination/"model-contract.txt").write_text(f"gain={model.initial_gain_scale}\nzeros={model.zeros_multiplier}\npoles={model.poles_multiplier}\n")
if __name__=="__main__": main()
