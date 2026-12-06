#!/usr/bin/env python3
"""Explicit local CUDA qualification; publish only a passing, verified report."""
import argparse,ctypes,fcntl,importlib.util,os,runpy,signal,stat,subprocess,sys,tempfile
from pathlib import Path
from rvc_precision_import import digest,read_report

def acquire():
    path=os.environ.get('LLL_GPU_INIT_LOCK_DIR') or os.environ.get('XDG_RUNTIME_DIR') or f'/run/user/{os.geteuid()}'
    if not os.path.isabs(path):raise ValueError('Shared GPU initialization lock unavailable')
    root=os.open(path,os.O_RDONLY|os.O_DIRECTORY|os.O_NOFOLLOW|os.O_CLOEXEC)
    try:
        s=os.fstat(root)
        if s.st_uid!=os.geteuid() or s.st_mode&0o77:raise ValueError('Private GPU lock directory required')
        fd=os.open('lll-gpu-init-v1.lock',os.O_CREAT|os.O_RDWR|os.O_NOFOLLOW|os.O_NONBLOCK|os.O_CLOEXEC,0o600,dir_fd=root)
        try:
            s=os.fstat(fd)
            if not stat.S_ISREG(s.st_mode) or s.st_uid!=os.geteuid() or s.st_nlink!=1 or s.st_mode&0o77:raise ValueError('Invalid GPU lock')
            fcntl.flock(fd,fcntl.LOCK_EX|fcntl.LOCK_NB)
            return fd
        except BaseException:os.close(fd);raise
    finally:os.close(root)

def headroom():
    cuda=ctypes.CDLL('libcudart.so.12')
    free,total=ctypes.c_size_t(),ctypes.c_size_t()
    if cuda.cudaSetDevice(0) or cuda.cudaMemGetInfo(ctypes.byref(free),ctypes.byref(total)):
        raise RuntimeError('CUDA device 0 unavailable')
    if free.value<5000*1024**2:raise RuntimeError(f'CUDA qualification needs 5000 MiB free; found {free.value//1024**2}')

def qualify(a):
    source=a.source.resolve(strict=True);root=a.root.resolve(strict=True)
    if not root.is_dir():raise ValueError('Existing qualification directory required')
    if (source/'decoder-precision.json').exists():raise ValueError('Select the original FP32 package')
    worker=str(a.worker.resolve(strict=True))
    verify='--verify-retrieval-package' if (source/'retrieval.manifest').is_file() else '--verify-package'
    subprocess.run([worker,verify,str(source)],check=True,timeout=60)
    decoder=source/'voice.dec.onnx';sha=digest(decoder)
    manifest=(source/'voice.manifest').read_text().splitlines()
    if len(manifest)!=3 or manifest[2]!=sha+'  voice.dec.onnx':raise ValueError('Source decoder no longer matches manifest')
    target=root/('decoder-'+sha)
    if target.exists() or target.is_symlink():raise FileExistsError(target)
    if a.modules:
        modules=a.modules.resolve(strict=True)
        if not modules.is_dir():raise ValueError('Invalid local Python module directory')
        sys.path.insert(0,str(modules))
    fd=acquire()
    try:
        headroom()
        with tempfile.TemporaryDirectory(prefix='.rvc-qualify-',dir=root) as tmp:
            stage=Path(tmp)/'report'
            script=Path(__file__).with_name('benchmark-rvc-decoder-precision.py')
            argv=sys.argv
            try:
                sys.argv=[str(script),'--decoder',str(decoder),'--output',str(stage)]
                try:runpy.run_path(str(script),run_name='__main__')
                except SystemExit as e:
                    if e.code!=0:raise
            finally:sys.argv=argv
            report=read_report(stage/'report.json')
            if report['source_sha256']!=sha or digest(decoder)!=sha or digest(stage/'candidate-unseeded.onnx')!=report['candidate_sha256']:
                raise ValueError('Qualification digest mismatch')
            spec=importlib.util.spec_from_file_location('rvc_publish',Path(__file__).with_name('prepare-rvc-import.py'))
            m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m);m.publish(stage,target)
    finally:os.close(fd)
    print('Qualified report:',target/'report.json',flush=True)
    print('RVC_DECODER_QUALIFIED',flush=True)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for n in ('source','worker','root'):p.add_argument('--'+n,type=Path,required=True)
    p.add_argument('--modules',type=Path,help='Optional explicit trusted local Python module directory')
    def cancelled(*_):raise SystemExit(130)
    signal.signal(signal.SIGTERM,cancelled)
    qualify(p.parse_args())
