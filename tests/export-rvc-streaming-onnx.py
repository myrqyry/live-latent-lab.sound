import argparse, sys, importlib.util, json
from pathlib import Path
import torch
from safetensors import safe_open
from safetensors.torch import load_file
from transformers import HubertConfig
parser=argparse.ArgumentParser(description='Export local RVC v2 F0 models for isolated ONNX qualification')
parser.add_argument('mode',choices=('voice','hubert','rmvpe'));parser.add_argument('--output',type=Path,required=True);parser.add_argument('--upstream',type=Path,required=True);parser.add_argument('--contentvec',type=Path,required=True);parser.add_argument('--pitch',type=Path,required=True);parser.add_argument('--pitch-source',type=Path,required=True);parser.add_argument('--voice',type=Path,required=True);args=parser.parse_args()
root=args.output.resolve();root.mkdir(parents=True,exist_ok=True);upstream=args.upstream.resolve();sys.path.insert(0,str(upstream));sys.path.insert(0,str(upstream/'scripts'))
from infer.hubert import HubertModelWithFinalProj
from convert_hubert_to_onnx import HubertV2Wrapper
import convert_rvc_to_onnx as rvc
# Force the legacy exporter and safe weights-only checkpoint loading;
# do not mutate upstream scripts or trust arbitrary pickles.
export=torch.onnx.export
def legacy(*a,**kw):return export(*a,**kw,dynamo=False)
torch.onnx.export=legacy
torch.set_num_threads(4);torch.set_num_interop_threads(1);torch.manual_seed(7)
mode=args.mode
outputs={'hubert':['hubert.onnx'],'rmvpe':['rmvpe.onnx'],'voice':['voice.enc.onnx','voice.dec.onnx','voice.json']}
if any((root/name).exists() for name in outputs[mode]):raise FileExistsError('Refusing to overwrite existing qualification graphs')
if mode=='hubert':
 path=args.contentvec
 with safe_open(str(path),framework='pt') as f:config=HubertConfig.from_dict(json.loads(f.metadata()['config']))
 config._attn_implementation='eager';model=HubertModelWithFinalProj(config).eval();state=load_file(str(path));model.load_state_dict(state,strict=True);del state
 wrapper=HubertV2Wrapper(model).eval();dummy=torch.zeros(1,16000)
 with torch.no_grad():torch.onnx.export(wrapper,(dummy,),str(root/'hubert.onnx'),input_names=['input_values'],output_names=['features'],opset_version=17,dynamic_axes={'input_values':{1:'samples'},'features':{1:'frames'}})
elif mode=='rmvpe':
 spec=importlib.util.spec_from_file_location('rmvpe_local',args.pitch_source);m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)
 net=m.E2E(4,1,(2,2)).eval();net.load_state_dict(torch.load(args.pitch,map_location='cpu',weights_only=True),strict=True)
 with torch.no_grad():torch.onnx.export(net,(torch.zeros(1,128,64),),str(root/'rmvpe.onnx'),input_names=['mel'],output_names=['salience'],opset_version=17,dynamic_axes={'mel':{2:'frames'},'salience':{1:'frames'}})
elif mode=='voice':
 cpt=torch.load(args.voice,map_location='cpu',weights_only=True);assert cpt['version']=='v2' and cpt['f0']==1
 cfg=list(cpt['config']);cfg[-3]=cpt['weight']['emb_g.weight'].shape[0];net=rvc.SYNTHESIZER_CLASS[('v2',1)](*cfg,is_half=False);del net.enc_q;net.load_state_dict(cpt['weight'],strict=True);net.eval();net.remove_weight_norm();meta={'version':'v2','if_f0':1,'tgt_sr':cfg[-1],'n_spk':cfg[-3],'inter_channels':cfg[2],'config':cfg};rvc.patch_attention_for_onnx()
 with torch.no_grad():rvc.export_split(net,root/'voice.enc.onnx',root/'voice.dec.onnx',meta,17,False)
 (root/'voice.json').write_text(json.dumps(meta,indent=2))
else:raise ValueError(mode)
print('EXPORTED',mode,flush=True)
