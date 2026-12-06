"""Exercise real PCM streaming over the existing reader Unix socket."""
import http.client, json, socket, sys, hashlib, time
class UnixHTTP(http.client.HTTPConnection):
    def connect(self):
        self.sock=socket.socket(socket.AF_UNIX,socket.SOCK_STREAM)
        self.sock.settimeout(self.timeout);self.sock.connect(sys.argv[1])

def request(body,path='/v1/audio/stream'):
    c=UnixHTTP('localhost',timeout=45)
    c.request('POST',path,json.dumps(body),{'Content-Type':'application/json'})
    return c,c.getresponse()

body={'model':'zonos3','voice':'Savannah_en-American_F_1','input':'The old lighthouse keeper climbed the spiral stairs every evening. He could hear the sea from the top of the tower.','response_format':'pcm16','retention_ttl':30,'options':{'seed':42}}
results=[]
for i in range(2):
    t=time.monotonic();c,r=request(body)
    try:
        assert r.status==200,('stream status',r.status)
        assert r.chunked and r.getheader('Content-Type')=='audio/pcm;rate=44100;encoding=signed-int;bits=16'
        assert r.getheader('X-Sound-TTS-Options')=='1'
        parts=[];first=None
        while True:
            b=r.read1(8192)
            if not b:break
            if first is None:first=time.monotonic()-t
            parts.append(b)
        pcm=b''.join(parts);assert 88200<len(pcm)<=3528000 and len(pcm)%2==0 and any(pcm)
        assert len(parts)>2
        results.append(hashlib.sha256(pcm).hexdigest());print('READER_STREAM',i,'first',round(first,3),'end',round(time.monotonic()-t,3),'bytes',len(pcm),flush=True)
    finally:c.close()
assert results[0]==results[1]
for change in ({'model':'piper'},{'response_format':'wav'},{'voice':'invalid'},{'options':{'speed':0}}):
    c,r=request({**body,**change})
    try:assert r.status==400,(change,r.status)
    finally:c.close()
print('ZONOS_READER_STREAM_PASS deterministic=1 invalid=1')
