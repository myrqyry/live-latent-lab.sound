import hashlib,json,tempfile
from pathlib import Path
from rvc_precision_import import apply_decoder
def sha(data):return hashlib.sha256(data).hexdigest()
with tempfile.TemporaryDirectory() as temp:
 root=Path(temp);p=root/'package';p.mkdir();q=root/'qualified';q.mkdir()
 old=b'original';new=b'candidate'
 (p/'voice.dec.onnx').write_bytes(old)
 (p/'voice.manifest').write_text('RVS1-VOICE-V1 32000 192 768 0\n'+'a'*64+'  voice.enc.onnx\n'+sha(old)+'  voice.dec.onnx\n')
 (p/'preparation.json').write_text(json.dumps({'voice_decoder_sha256':sha(old),'verified':True}))
 (q/'candidate-unseeded.onnx').write_bytes(new)
 report={'schema':'rvc-decoder-precision-v1','source_sha256':sha(old),'candidate_sha256':sha(new),'candidate_bytes':len(new),'pass':True,'seeded_reference_repeat_exact':True,'cases':[{'relative_l2':.001,'max_abs':.001,'pass':True}]*8}
 report.update({k:{'heavy':{'CUDAExecutionProvider':1,'CPUExecutionProvider':0}} for k in ('reference','candidate')})
 path=q/'report.json'
 for bad in ({'source_sha256':'0'*64},{'candidate_sha256':'0'*64},{'pass':False},{'cases':[]},{'cases':[{'relative_l2':float('nan'),'max_abs':0,'pass':True}]*8},{'schema':'unknown'}):
  path.write_text(json.dumps(report|bad))
  try:apply_decoder(p,path)
  except ValueError:pass
  else:raise AssertionError(bad)
  assert (p/'voice.dec.onnx').read_bytes()==old
 path.write_text(json.dumps(report));apply_decoder(p,path)
 assert (p/'voice.dec.onnx').read_bytes()==new and not (p/'voice.dec.onnx').is_symlink()
 assert sha(new) in (p/'voice.manifest').read_text()
 assert json.loads((p/'preparation.json').read_text())['voice_decoder_sha256']==sha(new)
 assert json.loads((p/'decoder-precision.json').read_text())==report
print('RVC_PRECISION_IMPORT PASS')
