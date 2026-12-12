"""Validate offline GGUF conversion on a tiny synthetic file, without a model or GPU."""
import pathlib,struct,subprocess,sys,tempfile
exe=pathlib.Path(sys.argv[1]).resolve()
def header(tensors):
    out=bytearray(b'GGUF'+struct.pack('<IQQ',3,len(tensors),0))
    for name,shape,kind,offset in tensors:
        b=name.encode();out+=struct.pack('<Q',len(b))+b+struct.pack('<I',len(shape))+struct.pack('<'+'Q'*len(shape),*shape)+struct.pack('<IQ',kind,offset)
    return bytes(out).ljust((len(out)+31)//32*32,b'\0')
def info(path):
    with path.open('rb') as f:
        def rd(fmt):return struct.unpack('<'+fmt,f.read(struct.calcsize('<'+fmt)))
        assert f.read(4)==b'GGUF';version,n,k=rd('IQQ');assert (version,k)==(3,0)
        tensors=[]
        for i in range(n):
            name=f.read(rd('Q')[0]).decode();shape=rd('Q'*rd('I')[0]);ty,off=rd('IQ');tensors.append((name,shape,ty,off))
        data=f.read((-f.tell())%32);assert not any(data)
        return tensors,f.read()
with tempfile.TemporaryDirectory(prefix='moshi-quant-test-') as tmp:
    root=pathlib.Path(tmp);source=root/'source.gguf';target=root/'q4.gguf'
    # 64x2 F32, vector F32, unaligned matrix, small protected output head.
    tensors=[('lm.transformer.linear.weight',(64,2),0,0),('lm.norm.weight',(8,),0,512),('lm.odd.weight',(3,2),0,544),('lm.extra_heads.0.weight',(64,2),0,576),('lm.depformer.linear.weight',(64,2),0,1088)]
    weights=struct.pack('<128f',*([.25,-.5,.75,-1.0]*32))
    bias=struct.pack('<8f',*range(8))
    odd=struct.pack('<6f',*range(6))
    original=header(tensors)+weights+bias+odd.ljust(32,b'\0')+weights+weights
    source.write_bytes(original)
    subprocess.run([str(exe),str(source),str(target),'q4_0'],check=True)
    meta,data=info(target)
    assert [(n,s,t) for n,s,t,_ in meta]==[(n,s,2 if i in (0,4) else t) for i,(n,s,t,_) in enumerate(tensors)],meta
    assert data[meta[1][3]:meta[1][3]+32]==bias
    assert data[meta[2][3]:meta[2][3]+24]==odd
    assert data[meta[3][3]:meta[3][3]+512]==weights
    assert target.stat().st_size<source.stat().st_size and source.read_bytes()==original
    selective=root/'selective.gguf'
    subprocess.run([str(exe),str(source),str(selective),'q4_0-transformer'],check=True)
    selective_meta,selective_data=info(selective)
    assert [(n,s,t) for n,s,t,_ in selective_meta]==[(n,s,2 if i==0 else t) for i,(n,s,t,_) in enumerate(tensors)]
    assert selective_data[selective_meta[4][3]:selective_meta[4][3]+512]==weights
    q8=root/'q8.gguf'
    subprocess.run([str(exe),str(source),str(q8),'q8_0'],check=True)
    q8_meta,q8_data=info(q8)
    assert [t[2] for t in q8_meta]==[8,0,0,0,8]
    q8select=root/'q8select.gguf'
    subprocess.run([str(exe),str(source),str(q8select),'q8_0-transformer'],check=True)
    assert [t[2] for t in info(q8select)[0]]==[8,0,0,0,0]
    invalid=root/'nonfinite.gguf'
    invalid.write_bytes(header([('lm.transformer.weight',(64,2),0,0)])+struct.pack('<128f',float('nan'),*([1.]*127)))
    invalid_out=root/'bad.gguf'
    assert subprocess.run([str(exe),str(invalid),str(invalid_out),'q4_0']).returncode!=0
    assert not invalid_out.exists()
    saved=target.read_bytes()
    assert subprocess.run([str(exe),str(source),str(target),'q4_0']).returncode!=0
    assert target.read_bytes()==saved
    assert subprocess.run([str(exe),str(source),str(source),'q4_0']).returncode!=0
    assert source.read_bytes()==original
print('MOSHI_QUANTIZE_FORMAT_PASS=1')
