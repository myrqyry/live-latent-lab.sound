"""Consume a trusted local CUDA qualification report in a private staging package."""
import hashlib
import json
import math
import os
import shutil
from pathlib import Path

def digest(path):
    with path.open('rb') as f:
        return hashlib.file_digest(f,'sha256').hexdigest()

def read_report(report_path):
    report_path=Path(report_path).resolve(strict=True)
    if not report_path.is_file() or not 0<report_path.stat().st_size<=65536:
        raise ValueError('Invalid decoder qualification report')
    report=json.loads(report_path.read_text())
    if report.get('schema')!='rvc-decoder-precision-v1' or report.get('pass') is not True or report.get('seeded_reference_repeat_exact') is not True:
        raise ValueError('A passing versioned decoder qualification report is required')
    cases=report.get('cases')
    def metric(v,limit):
        return type(v) in (float,int) and math.isfinite(v) and 0<=v<=limit
    if not isinstance(cases,list) or len(cases)!=8 or not all(isinstance(c,dict) and c.get('pass') is True and metric(c.get('relative_l2'),.02) and metric(c.get('max_abs'),.02) for c in cases):
        raise ValueError('Decoder numerical gate failed')
    for name in ('reference','candidate'):
        counts=report.get(name,{}).get('heavy',{})
        if type(counts.get('CUDAExecutionProvider')) is not int or counts['CUDAExecutionProvider']<=0 or type(counts.get('CPUExecutionProvider')) is not int or counts['CPUExecutionProvider']!=0:
            raise ValueError('Decoder CUDA qualification gate failed')
    return report

def discover_report(root, source_sha, limit=4096):
    """Bounded metadata discovery; never follow directory symlinks or select ambiguously."""
    root=Path(root)
    if not root.is_absolute() or not root.is_dir():
        raise ValueError('Choose an absolute qualification root')
    pending=[(root,0)];seen=0;matches=[]
    while pending:
        path,depth=pending.pop()
        with os.scandir(path) as entries:
            for item in entries:
                seen+=1
                if seen>limit:raise ValueError('Qualification scan limit reached; choose a narrower root or explicit report')
                if item.name.startswith('.') or item.is_symlink():continue
                if item.is_dir(follow_symlinks=False) and depth<3:
                    pending.append((Path(item.path),depth+1))
                elif item.name=='report.json' and item.is_file(follow_symlinks=False):
                    try:
                        report=read_report(Path(item.path))
                        candidate=Path(item.path).parent/'candidate-unseeded.onnx'
                        if report.get('source_sha256')==source_sha and candidate.is_file() and 0<candidate.stat().st_size<=512*1024**2 and candidate.stat().st_size==report.get('candidate_bytes'):
                            matches.append(Path(item.path))
                    except (ValueError,OSError,TypeError,AttributeError):continue
    if len(matches)!=1:raise ValueError(f'Expected one matching qualified decoder report; found {len(matches)}. Select an explicit report if ambiguous.')
    return matches[0]

def apply_decoder(package, report_path):
    report_path=Path(report_path).resolve(strict=True)
    report=read_report(report_path)
    old=package/'voice.dec.onnx'
    manifest=package/'voice.manifest'
    lines=manifest.read_text().splitlines()
    source_sha=digest(old)
    if len(lines)!=3 or lines[2]!=source_sha+'  voice.dec.onnx' or report.get('source_sha256')!=source_sha:
        raise ValueError('Qualification source does not match imported decoder')
    candidate=report_path.parent/'candidate-unseeded.onnx'
    if not candidate.is_file() or not 0<candidate.stat().st_size<=512*1024**2 or candidate.stat().st_size!=report.get('candidate_bytes'):
        raise ValueError('Missing or invalid qualified candidate')
    # Own the qualified bytes; verify the copy rather than trusting the source path.
    staged=package/'decoder-candidate.tmp'
    with candidate.open('rb') as source,staged.open('xb') as dest:
        shutil.copyfileobj(source,dest,1024*1024)
    sha=digest(staged)
    if staged.stat().st_size!=report['candidate_bytes'] or sha!=report.get('candidate_sha256'):
        staged.unlink()
        raise ValueError('Qualified candidate digest mismatch')
    prep=package/'preparation.json'
    meta=json.loads(prep.read_text())
    if meta.get('voice_decoder_sha256')!=source_sha:
        raise ValueError('Inconsistent preparation metadata')
    staged.replace(old)
    lines[2]=sha+'  voice.dec.onnx'
    manifest.write_text('\n'.join(lines)+'\n')
    meta.update(decoder_precision='fp32-source-fp16-synthesis',source_decoder_sha256=source_sha,voice_decoder_sha256=sha)
    prep.write_text(json.dumps(meta,indent=2)+'\n')
    (package/'decoder-precision.json').write_text(json.dumps(report,indent=2)+'\n')
