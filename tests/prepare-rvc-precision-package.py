#!/usr/bin/env python3
"""Clone a verified prepared package with a previously qualified decoder. CPU-only."""
import argparse,json,shutil,signal,subprocess,tempfile
from pathlib import Path
from rvc_precision_import import digest,apply_decoder,discover_report
import importlib.util

def prepare(a):
    source=a.source.resolve(strict=True)
    target=a.output.absolute()
    if target.exists() or target.is_symlink():raise FileExistsError(target)
    if (source/'decoder-precision.json').exists():raise ValueError('Select the original FP32 package')
    indexed=(source/'retrieval.manifest').is_file()
    verify='--verify-retrieval-package' if indexed else '--verify-package'
    worker=str(a.worker.resolve(strict=True))
    subprocess.run([worker,verify,str(source)],check=True,timeout=60)
    manifest=(source/'voice.manifest').read_text().splitlines()
    source_sha=manifest[2].split()[0]
    report=a.report or discover_report(a.qualification_root,source_sha)
    print('Selected qualification report:',report,flush=True)
    target.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='.rvc-precision-',dir=target.parent) as tmp:
        stage=Path(tmp)/'package';stage.mkdir()
        for name in ('hubert.onnx','fcpe.onnx' if (source/'fcpe.onnx').is_file() else 'rmvpe.onnx')+(('retrieval.index',) if indexed else ()):
            (stage/name).symlink_to((source/name).resolve(strict=True))
        for name in ('voice.enc.onnx','voice.dec.onnx','voice.manifest','voice.json','static-encoder.json','preparation.json'):
            p=source/name
            if name in ('voice.json','static-encoder.json','preparation.json') and not p.exists():continue
            limit=512*1024**2 if name.endswith('.onnx') else 65536
            if not p.is_file() or not 0<p.stat().st_size<=limit:raise ValueError('Invalid source asset: '+name)
            shutil.copyfile(p,stage/name)
        if not (stage/'preparation.json').exists():
            (stage/'preparation.json').write_text(json.dumps({'voice_decoder_sha256':source_sha,'derived_from_prepared_package':True})+'\n')
        apply_decoder(stage,report)
        if indexed:
            lines=(source/'retrieval.manifest').read_text().splitlines()
            if len(lines)!=4 or lines[1:3]!=[manifest[1].split()[0],source_sha]:raise ValueError('Source retrieval binding changed')
            lines[2]=digest(stage/'voice.dec.onnx')
            (stage/'retrieval.manifest').write_text('\n'.join(lines)+'\n')
            (stage/'retrieval.json').write_text(json.dumps(dict(voice_encoder_sha256=lines[1],voice_decoder_sha256=lines[2],index_sha256=lines[3],blend=.5,verified=True),indent=2)+'\n')
        subprocess.run([worker,verify,str(stage)],check=True,timeout=60)
        prep=stage/'preparation.json';meta=json.loads(prep.read_text())
        meta.update(verified=True,derived_from_prepared_package=True)
        prep.write_text(json.dumps(meta,indent=2)+'\n')
        spec=importlib.util.spec_from_file_location('rvc_publish',Path(__file__).with_name('prepare-rvc-import.py'))
        m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m);m.publish(stage,target)
    print('RVC_OBS_IMPORT_READY',target,flush=True)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('source','worker','output'):p.add_argument('--'+name,type=Path,required=True)
    group=p.add_mutually_exclusive_group(required=True)
    group.add_argument('--report',type=Path);group.add_argument('--qualification-root',type=Path)
    def cancelled(*_):raise SystemExit(130)
    signal.signal(signal.SIGTERM,cancelled)
    prepare(p.parse_args())
