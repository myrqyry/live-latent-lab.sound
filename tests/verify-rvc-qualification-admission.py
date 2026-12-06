"""Test the exact private shared inode contract without loading CUDA."""
import importlib.util,os,tempfile
from pathlib import Path
spec=importlib.util.spec_from_file_location('qualification',Path(__file__).with_name('qualify-rvc-decoder.py'))
m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)
with tempfile.TemporaryDirectory() as d:
    root=Path(d);os.environ['LLL_GPU_INIT_LOCK_DIR']=d
    fd=m.acquire()
    try:
        assert (root/'lll-gpu-init-v1.lock').stat().st_mode&0o777==0o600
        try:m.acquire()
        except BlockingIOError:pass
        else:raise AssertionError('Concurrent lock accepted')
    finally:os.close(fd)
    fd=m.acquire();os.close(fd)
    root.chmod(0o755)
    try:m.acquire()
    except ValueError:pass
    else:raise AssertionError('Nonprivate root accepted')
    root.chmod(0o700)
    lock=root/'lll-gpu-init-v1.lock'
    lock.unlink();lock.symlink_to(root/'unrelated')
    try:m.acquire()
    except OSError:pass
    else:raise AssertionError('Symlink lock accepted')
print('RVC_QUALIFICATION_ADMISSION PASS')
