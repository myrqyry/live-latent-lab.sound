"""Deterministic malformed checkpoint regression corpus; no external models."""
import argparse,io,pickle,struct,subprocess,zipfile,os,resource
from pathlib import Path
p=argparse.ArgumentParser()
p.add_argument('--probe',type=Path,required=True)
p.add_argument('--fixture',type=Path,required=True)
a=p.parse_args()
raw=a.fixture.read_bytes()
with zipfile.ZipFile(io.BytesIO(raw)) as z:
    entries={n:z.read(n) for n in z.namelist()}
    key=next(n for n in entries if n.endswith('/data.pkl'))
eocd=raw.rfind(b'PK\x05\x06');cd=struct.unpack_from('<I',raw,eocd+16)[0]
def mutate(offset,fmt,value):
    b=bytearray(raw);struct.pack_into(fmt,b,offset,value);return bytes(b)
def with_pickle(data):
    b=io.BytesIO()
    with zipfile.ZipFile(b,'w',compression=zipfile.ZIP_STORED) as z:
        for n,v in entries.items():z.writestr(n,data if n==key else v)
    return b.getvalue()
cyclic=[];cyclic.append(cyclic)
deep=None
for _ in range(100):deep=[deep]
base=dict(version='v2',f0=1,weight={},config=[])
cases={
    'central-name-length':mutate(cd+28,'<H',65535),
    'central-extra-length':mutate(cd+30,'<H',65535),
    'central-local-offset':mutate(cd+42,'<I',0xfffffffe),
    'local-extra-length':mutate(28,'<H',65535),
    'central-size':mutate(cd+24,'<I',0xffffffff),
    'truncated':raw[:-10],
    'cyclic-config':with_pickle(pickle.dumps(base|{'config':cyclic},protocol=2)),
    'deep-config':with_pickle(pickle.dumps(base|{'config':deep},protocol=2)),
    'truncated-global':with_pickle(b'\x80\x02cunterminated'),
    'invalid-stack':with_pickle(b'\x80\x02}a.'),
    'unknown-reducer':with_pickle(b'\x80\x02cbuiltins\ncomplex\n)R.'),
    'bad-mark':with_pickle(b'\x80\x02}(0t.'),
}
def limits():
    resource.setrlimit(resource.RLIMIT_CORE,(0,0))
for name,data in cases.items():
    target=a.fixture.parent/(name+'.pth');target.write_bytes(data)
    r=subprocess.run([str(a.probe),str(target)],capture_output=True,timeout=10,preexec_fn=limits,env={**os.environ,'ASAN_OPTIONS':'detect_leaks=1:halt_on_error=1','UBSAN_OPTIONS':'halt_on_error=1'})
    if r.returncode!=1 or b'AddressSanitizer' in r.stderr or b'runtime error:' in r.stderr:
        raise AssertionError((name,r.returncode,r.stderr[:1000]))
    print(name,'rejected',flush=True)
print('MOBILE_RVC_MALFORMED PASS',len(cases))
