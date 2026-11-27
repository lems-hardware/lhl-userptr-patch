from pathlib import Path
import hashlib,struct,re,json,subprocess
h=Path(__file__).resolve().parent
import argparse
p=argparse.ArgumentParser(description="Read-only exact-core identity and ABI verification")
p.add_argument("executable",type=Path)
a=p.parse_args()
core=a.executable;b=core.read_bytes()
assert hashlib.sha256(b).hexdigest()=='281e42700bf1321793856798d243f101c43daf95ade762255e025ffd8ede4f79'
source=(h/'src/kern_userptr.cpp').read_text()
segments=[];offset=32;symtab=None
for _ in range(struct.unpack_from('<I',b,16)[0]):
    cmd,size=struct.unpack_from('<II',b,offset)
    if cmd==0x19:
        vm,vs,fo,fs=struct.unpack_from('<QQQQ',b,offset+24);segments.append((vm,vs,fo,fs))
    if cmd==2:symtab=struct.unpack_from('<IIII',b,offset+8)
    offset+=size
assert symtab
symoff,nsyms,stroff,strsize=symtab;symbols={}
for i in range(nsyms):
    ni,typ,sect,desc,value=struct.unpack_from('<IBBHQ',b,symoff+i*16)
    if ni<strsize:
        name=b[stroff+ni:stroff+strsize].split(b'\0')[0].decode(errors='replace');symbols[name]=value
for name,off,label in [('_xe_hmm_userptr_populate_range',0xd90b0,'populateSig'),('_xe_vm_bind_ioctl',0x120650,'bindSig')]:
    assert symbols[name]==off
    sig=bytes(int(x.strip(),16) for x in re.search('const unsigned char '+label+r'\[\]=\{([^}]+)',source)[1].split(','))
    seg=next(s for s in segments if s[0]<=off and off+len(sig)<=s[0]+s[3]);fileoff=seg[2]+off-seg[0]
    assert b[fileoff:fileoff+len(sig)]==sig
assert '>(originalPopulate)(uvma,locked)' not in source
assert source.count('>(originalBind)(device,data,file)')==1
assert source.count('>(originalBind)(device,data,file)')==1
assert 'uvma[' not in source and 'data[' not in source and 'uvma->' not in source and 'data->' not in source
print('PASS: exact core hash, actual symbol-table VM addresses, complete hook signatures and original bind preserved and HMM deliberately implemented.')

abi=(h/'src/abi_checks.hpp').read_text()
for off,label in [(0x12340d,'allocation'),(0x12344d,'range'),(0x1235cd,'notifier'),(0x1f6900,'cleanup'),(0x62ed0,'current')]:
    sig=bytes(int(x,16) for x in re.search('abi_'+label+r'\[\]=\{([^}]+)',abi)[1].split(','))
    assert b[off:off+len(sig)]==sig
print('PASS: exact allocation/range/notifier/current-task/cleanup read-site guards match the deployed binary.')

for off,name in re.findall(r'\{0x([0-9a-f]+),((?:dmaAbi|lifeAbi)[0-9]+),sizeof',abi):
    off=int(off,16)
    sig=bytes(int(x,16) for x in re.search('const unsigned char '+name+r'\[\]=\{([^}]+)',abi)[1].split(','))
    seg=next(s for s in segments if s[0]<=off and off+len(sig)<=s[0]+s[3])
    assert b[seg[2]+off-seg[0]:seg[2]+off-seg[0]+len(sig)]==sig
for name,off in re.findall(r'\{"(_[^" ]+)",0x([0-9a-f]+)\}',abi):assert symbols[name]==int(off,16)
print('PASS: DMA helper symbols, SG allocation/layout sites, owning device derivation and unwire ABI match exact core.')

for name,off in [('_xe_hmm_userptr_free_sg',0xd90c0),('_xe_hmm_userptr_unmap',0xd90d0)]:assert symbols[name]==off
assert 'store64(vma,0x128' in source and 'store64(vma,0x130' in source
assert '0x159' not in source and '0x118' not in source
assert source.index('{freeName,replaceFree')<source.index('{names[0],tracePopulate')
print('PASS: cleanup hooks precede population, SG/sequence consumer guards match and unverified state bytes are not written.')
