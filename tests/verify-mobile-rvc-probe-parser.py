import importlib.util
from pathlib import Path
spec=importlib.util.spec_from_file_location('probe',Path(__file__).with_name('verify-mobile-rvc-checkpoint.py'))
m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)
good='CONFIG [1,2]\nTENSOR example f16 1,2 '+'a'*64+'\nMOBILE_RVC_CHECKPOINT_PROBE 1\n'
assert m.parse(good)[1]['example']==('f16',[1,2],'a'*64)
for bad in (good.replace('a'*64,'z'*64),good.replace('1,2 ','-1,2 '),good.replace('PROBE 1','PROBE 2'),good+good,good.split('MOBILE_RVC_CHECKPOINT_PROBE')[0]):
    try:m.parse(bad)
    except ValueError:pass
    else:raise AssertionError('invalid record accepted')
print('MOBILE_RVC_PROBE_PARSER PASS')
