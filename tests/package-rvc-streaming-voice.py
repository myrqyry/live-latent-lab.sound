#!/usr/bin/env python3
"""Stage a trusted local 32/40/48 kHz RVC v2 F0 export with pinned common graphs.
The manifest checks integrity and a narrow geometry contract, not authenticity.
"""
import argparse, hashlib, json, shutil, tempfile
from pathlib import Path
COMMON={'hubert.onnx':'e582dc5cf7feb2fd187f4325703812d36b350df7de83cab16f4d89d1a9a4750c','rmvpe.onnx':'2874a2e62bc56a0262da6fd3d9009df67a882e911c7ef3da4426f1d386888b6e'}

def digest(p):
    if not p.is_file() or not 0<p.stat().st_size<=512*1024*1024:raise ValueError(f'invalid graph: {p}')
    with p.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()

def inspect_graph(path,inputs,output):
    import onnx
    from onnx import TensorProto
    from onnx.external_data_helper import _get_all_tensors
    model=onnx.load(str(path),load_external_data=False)
    if any(t.data_location==TensorProto.EXTERNAL or t.external_data for t in _get_all_tensors(model)):raise ValueError('external ONNX tensor data is not supported')
    onnx.checker.check_model(model)
    def check(actual,expected):
        if len(actual)!=len(expected):raise ValueError('unexpected graph tensor count')
        for a,(name,dtype,shape) in zip(actual,expected):
            t=a.type.tensor_type
            if a.name!=name or t.elem_type!=dtype or len(t.shape.dim)!=len(shape):raise ValueError(f'unexpected tensor: {a.name}')
            for dim,want in zip(t.shape.dim,shape):
                if want is not None and dim.HasField('dim_value') and dim.dim_value!=want:raise ValueError(f'unexpected fixed dimension: {a.name}')
    check(model.graph.input,inputs)
    # Encoder export has ancillary tensors in addition to z. Only z is consumed.
    outputs=[x for x in model.graph.output if x.name==output[0]]
    check(outputs,[output])

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--shared',type=Path,required=True);p.add_argument('--voice',type=Path,required=True);p.add_argument('--output',type=Path,required=True);p.add_argument('--copy',action='store_true',help='Copy graphs instead of creating local symlinks');a=p.parse_args()
    source=a.voice.resolve();shared=a.shared.resolve();output=a.output.absolute()
    if output.exists() or output.is_symlink():raise FileExistsError(output)
    meta=json.loads((source/'voice.json').read_text());cfg=meta['config'];rate=meta['tgt_sr']
    if meta['version']!='v2' or meta['if_f0']!=1 or rate not in (32000,40000,48000) or meta['inter_channels']!=192 or not 1<=meta['n_spk']<=4096 or cfg[-1]!=rate or cfg[2]!=192:raise ValueError('Only 32/40/48 kHz v2 F0 / 192 latent / 768 feature exports are supported')
    import math
    if math.prod(cfg[12])!=rate//100:raise ValueError('unsupported decoder upsampling')
    hashes={name:digest(shared/name) for name in COMMON}
    if hashes!=COMMON:raise ValueError('shared graph hash mismatch')
    enc=source/'voice.enc.onnx';dec=source/'voice.dec.onnx';eh,dh=digest(enc),digest(dec)
    # ONNX FLOAT=1, INT64=7. Runtime also validates actual output shapes and finite samples.
    inspect_graph(enc,[('phone',1,(1,None,768)),('lengths',7,(1,)),('pitch',7,(1,None)),('sid',7,(1,)),('noise',1,(1,192,None))],('z',1,(1,192,None)))
    inspect_graph(dec,[('z',1,(1,192,None)),('nsff0',1,(1,None)),('sid',7,(1,))],('audio',1,(1,None)))
    output.parent.mkdir(parents=True,exist_ok=True)
    stage=Path(tempfile.mkdtemp(prefix='.rvc-package-',dir=output.parent))
    try:
        for name,path in {**{n:shared/n for n in COMMON},'voice.enc.onnx':enc,'voice.dec.onnx':dec,'voice.json':source/'voice.json'}.items():
            if a.copy:shutil.copyfile(path,stage/name)
            else:(stage/name).symlink_to(path.resolve(strict=True))
        (stage/'voice.manifest').write_text(f'RVS1-VOICE-V1 {rate} 192 768 0\n{eh}  voice.enc.onnx\n{dh}  voice.dec.onnx\n',encoding='ascii')
        if output.exists() or output.is_symlink():raise FileExistsError(output)
        stage.rename(output)
    except BaseException:
        shutil.rmtree(stage);raise
    print('RVC_VOICE_PACKAGE',output)
if __name__=='__main__':main()
