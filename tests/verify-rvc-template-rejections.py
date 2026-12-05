#!/usr/bin/env python3
"""Local importer rejection checks using existing trusted checkpoints."""
import argparse, importlib.util, tempfile
from pathlib import Path
import torch
p=argparse.ArgumentParser()
for name in ('template','checkpoint','wrong-rate'):p.add_argument('--'+name,type=Path,required=True)
a=p.parse_args()
spec=importlib.util.spec_from_file_location('rvc_import',Path(__file__).with_name('import-rvc-template.py'))
m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)
with tempfile.TemporaryDirectory(prefix='rvc-import-negative.') as tmp:
 root=Path(tmp)
 def reject(label,template,checkpoint,out,expected):
  try:m.import_voice(template,checkpoint,out)
  except (ValueError,FileExistsError) as e:
   assert expected in str(e),(label,str(e))
   print('REJECT',label,str(e),flush=True)
  else:raise AssertionError(label)
  if label!='existing':assert not out.exists()
 reject('rate',a.template,a.wrong_rate,root/'wrong','configuration')
 existing=root/'existing';existing.mkdir();(existing/'sentinel').write_text('unchanged')
 reject('existing',a.template,a.checkpoint,existing,'existing')
 assert (existing/'sentinel').read_text()=='unchanged'
 bad=root/'bad-template';bad.mkdir()
 for name in ('voice.enc.onnx','voice.dec.onnx'):(bad/name).symlink_to((a.template/name).resolve())
 (bad/'voice.json').write_text('{}')
 reject('metadata',bad,a.checkpoint,root/'bad-meta','Unqualified template metadata')
 c=torch.load(a.checkpoint,map_location='cpu',weights_only=True)
 c['weight'].pop('enc_p.emb_phone.bias')
 cp=root/'missing.pth';torch.save(c,cp)
 reject('missing weight',a.template,cp,root/'missing','Unmapped initializer')
 assert not list(root.glob('.rvc-import-*'))
print('RVC_TEMPLATE_REJECTIONS PASS',flush=True)
