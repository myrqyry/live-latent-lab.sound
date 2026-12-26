#!/usr/bin/env python3
"""Offline, local-only builder for a qualified Kitten 2 / MOSS speech pack.
Recompile only Kitten's pinned CLI with private file input; never edit upstream.
Do not include weights or enable this pack for redistribution.
"""
import argparse, hashlib, json, os, pathlib, re, shlex, shutil, subprocess, tempfile
P=pathlib.Path
def run(*args,**kw):return subprocess.run(args,check=True,**kw)
def sha(p):return hashlib.file_digest(p.open('rb'),'sha256').hexdigest()
def copy(src,dst):
    shutil.copy2(src,dst,follow_symlinks=True)
def main():
    ap=argparse.ArgumentParser()
    ap.add_argument('kitten',type=P,help='Already compiled Kitten C++ checkout')
    ap.add_argument('moss',type=P,help='Local MOSS Nano checkout')
    ap.add_argument('output',type=P,help='New local-only pack directory')
    a=ap.parse_args(); kitten=a.kitten.resolve();moss=a.moss.resolve();out=a.output.resolve()
    if out.exists() or a.output.is_symlink():raise SystemExit('Destination already exists')
    if os.uname().sysname!='Linux' or os.uname().machine!='x86_64':raise SystemExit('Only Linux x86_64 qualified')
    main=kitten/'tools/kitten-tts/main.cpp';rt=moss/'ort_cpu_runtime.py'
    if sha(main)!='29cc003e1340fc5543a82b503a1194085952a792dea617840096c7152fee8893' or sha(rt)!='99477efaff28c12c0c8e16a6b4aab4e880a70851693fa303d932415ba180cbd5':raise SystemExit('Unqualified upstream source revision')
    build=kitten/'build'; entry=next(x for x in json.loads((build/'compile_commands.json').read_text()) if P(x['file']).resolve()==main)
    cwd=P(entry['directory']);link=cwd/'CMakeFiles/kitten-tts.dir/link.txt'
    source=main.read_text()
    old='    kitten_text_processing::Normalizer normalizer(get("--data",KITTEN_DEFAULT_DATA));'
    new='''    if(args.count("--text-file")) {
        if(args.count("--text")) throw std::runtime_error("choose one text input");
        std::ifstream f(args.at("--text-file"), std::ios::binary);
        char buf[129]; if(!f) throw std::runtime_error("cannot open private input");
        f.read(buf,sizeof(buf)); const auto n=f.gcount();
        if(n<=0 || n>128 || !f.eof()) throw std::runtime_error("invalid private input length");
        args["--text"]=std::string(buf,static_cast<size_t>(n));
        if(args.at("--text").find(char(0))!=std::string::npos) throw std::runtime_error("invalid private input");
    }
'''+old
    assert source.count(old)==1
    source=source.replace(old,new).replace('"--model","--text","--voice"','"--model","--text","--text-file","--voice"').replace('  kitten-tts --text TEXT','  kitten-tts --text-file FILE or --text TEXT')
    with tempfile.TemporaryDirectory(prefix='sound-extra-build-',dir=out.parent) as temp:
        tmp=P(temp);src=tmp/'main.cpp';obj=tmp/'main.o';src.write_text(source)
        cmd=shlex.split(entry['command']);cmd[cmd.index('-o')+1]=str(obj);cmd[cmd.index('-c')+1]=str(src);cmd.extend(['-iquote',str(main.parent)])
        run(*cmd,cwd=cwd)
        pack=tmp/'pack';bin=pack/'kitten/bin';bin.mkdir(parents=True);exe=bin/'kitten-tts'
        cmd=shlex.split(link.read_text());cmd[cmd.index('CMakeFiles/kitten-tts.dir/main.cpp.o')]=str(obj);cmd[cmd.index('-o')+1]=str(exe)
        run(*cmd,cwd=cwd)
        # The original executable's ldd paths identify its already-built
        # non-system dependency closure. Copy library SONAMEs, not model files.
        deps=subprocess.check_output(['ldd',str(build/'bin/kitten-tts')],text=True)
        for name,path in re.findall(r'^\s*(\S+)\s+=>\s+(\/\S+)',deps,re.M):
            p=P(path)
            if p.is_relative_to(kitten.parent.parent.parent) or '/site-packages/torch/lib/' in path:
                copy(p,bin/name)
        for p in bin.iterdir():
            run('patchelf','--set-rpath','$ORIGIN',str(p))
        shutil.copytree(cwd/'text-processing/data',pack/'kitten/data',symlinks=False)
        klic=pack/'kitten/licenses';klic.mkdir()
        for src,name in [(kitten/'LICENSE','llama.txt'),(kitten/'tools/kitten-tts/LICENSE-KITTENTTS','kitten.txt'),(kitten/'vendor/kitten-text-processing/LICENSE','text-processing.txt'),(kitten/'vendor/kitten-text-processing/NOTICE','text-processing-NOTICE.txt'),(kitten/'vendor/kitten-text-processing/LICENSE-SACREMOSES','sacremoses.txt')]:copy(src,klic/name)
        torch_path=next(P(path).parent.parent for _,path in re.findall(r'^\s*(\S+)\s+=>\s+(\/\S+)',deps,re.M) if path.endswith('/libtorch_cpu.so'))
        for d in torch_path.parent.glob('torch-*.dist-info'):
            shutil.copytree(d,klic/d.name)
        for name in ('LICENSE','NOTICE'):
            if (torch_path/name).is_file():copy(torch_path/name,klic/('torch-'+name))
        mp=pack/'moss';(mp/'python').mkdir(parents=True)
        copy(rt,mp/'ort_cpu_runtime.py');copy(moss/'LICENSE',mp/'LICENSE')
        site=moss/'.venv/lib/python3.12/site-packages'
        for d in (site/'sentencepiece',site/'sentencepiece-0.2.2.dist-info'):
            if not d.is_dir():raise SystemExit('Missing qualified SentencePiece 0.2.2 CPU package')
            shutil.copytree(d,mp/'python'/d.name,ignore=shutil.ignore_patterns('__pycache__','*.pyc'))
        copy(P(__file__).parent/'extra-tts/model-pins.json',pack/'model-pins.json')
        (pack/'LOCAL-ONLY.txt').write_text('Qualified local development runtime; redistribution and licensing review pending. No model weights.\n')
        # Check standalone closure: every non-system dependency must resolve
        # inside the new pack, not the original build/virtualenv.
        ld=subprocess.check_output(['ldd',str(exe)],text=True,env={**os.environ,'LD_LIBRARY_PATH':str(bin)})
        if 'not found' in ld or str(kitten) in ld or '/site-packages/' in ld:raise SystemExit('Nonrelocatable native library closure')
        run(str(exe),'--help',stdout=subprocess.DEVNULL,env={**os.environ,'LD_LIBRARY_PATH':str(bin)})
        (pack/'PACK-SHA256.json').write_text(json.dumps({str(p.relative_to(pack)):sha(p) for p in sorted(pack.rglob('*')) if p.is_file()},indent=2)+'\n')
        os.rename(pack,out)
    print(out)
if __name__=='__main__':main()
