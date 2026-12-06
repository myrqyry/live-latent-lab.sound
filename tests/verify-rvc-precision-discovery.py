import tempfile,json
from pathlib import Path
from rvc_precision_import import discover_report
with tempfile.TemporaryDirectory() as d:
    root=Path(d);sha='a'*64
    def add(name,source,valid=True):
        p=root/name;p.mkdir()
        r={'schema':'rvc-decoder-precision-v1','source_sha256':source,'candidate_sha256':'b'*64,'candidate_bytes':3,'pass':valid,'seeded_reference_repeat_exact':True,'cases':[{'relative_l2':.001,'max_abs':.001,'pass':True}]*8}
        r.update({k:{'heavy':{'CUDAExecutionProvider':1,'CPUExecutionProvider':0}} for k in ('reference','candidate')})
        (p/'report.json').write_text(json.dumps(r));(p/'candidate-unseeded.onnx').write_bytes(b'abc')
        return p/'report.json'
    good=add('good',sha);add('other','c'*64);add('failed',sha,False)
    assert discover_report(root,sha)==good
    (root/'alias').symlink_to(good.parent,target_is_directory=True)
    assert discover_report(root,sha)==good
    add('ambiguous',sha)
    for limit in (4096,1):
        try:discover_report(root,sha,limit=limit)
        except ValueError:pass
        else:raise AssertionError('ambiguous/limited scan accepted')
    try:discover_report(root,'d'*64)
    except ValueError:pass
    else:raise AssertionError('missing match accepted')
print('RVC_PRECISION_DISCOVERY PASS')
