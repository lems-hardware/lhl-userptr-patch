"""Read-only package and provenance verification. Does not load a driver."""
from pathlib import Path
import hashlib,json,plistlib,struct,uuid,zipfile,re
p=Path(__file__).resolve().parents[1]
sha=lambda f:hashlib.sha256(f.read_bytes()).hexdigest()
manifest={}
for line in (p/'SHA256SUMS').read_text().splitlines():
 value,name=line.split('  ',1);assert name not in manifest and not Path(name).is_absolute() and '..' not in Path(name).parts
 manifest[name]=value;assert sha(p/name)==value,name
actual={str(f.relative_to(p)) for f in p.rglob('*') if f.is_file() and not any(x in ('.git','build','__pycache__') for x in f.relative_to(p).parts) and f.suffix!='.pyc' and f.name!='SHA256SUMS'}
assert set(manifest)==actual
record=json.loads((p/'provenance/build.json').read_text());rename=json.loads((p/'provenance/rename.json').read_text())
for root,product,ident in [('kexts','XeGfxUserptrFix',record['renamed_uuid']),('provenance/tested-kext','XeGfxUserptrTrace',record['tested_uuid'])]:
 bundle=p/root/(product+'.kext')/'Contents';info=plistlib.loads((bundle/'Info.plist').read_bytes());code=(bundle/'MacOS'/product).read_bytes()
 assert info['CFBundleIdentifier']=='org.lems-hardware.'+product and info['CFBundleExecutable']==product and info['CFBundleVersion']=='0.6.0'
 assert struct.unpack_from('<I',code)[0]==0xfeedfacf and struct.unpack_from('<I',code,4)[0]==0x01000007 and struct.unpack_from('<I',code,12)[0]==11
 offset=32;ids=[]
 for _ in range(struct.unpack_from('<I',code,16)[0]):
  cmd,size=struct.unpack_from('<II',code,offset);assert size>=8 and offset+size<=len(code)
  if cmd==0x1b:assert size==24;ids.append(str(uuid.UUID(bytes=code[offset+8:offset+24])).upper())
  offset+=size
 assert ids==[ident]
 assert sha(bundle/'MacOS'/product)==record['renamed_sha256' if product.endswith('Fix') else 'tested_sha256']
for name,expected in rename['tested_source_sha256'].items():
 original=p/'provenance/tested-source'/name;assert sha(original)==expected
 transformed=original.read_text()
 for before,after in rename['substitutions']:transformed=transformed.replace(before,after)
 assert transformed==(p/name).read_text(),name
assert (p/'src/abi_checks.hpp').read_bytes()==(p/'provenance/tested-source/src/abi_checks.hpp').read_bytes()
profiles=json.loads((p/'profiles.json').read_text())['profiles'];assert len(profiles)==1
block=(p/'src/supported_profiles.hpp').read_text().split('profiles[][16] = {')[1].split('};')[0]
ids={str(uuid.UUID(bytes=bytes(int(x,16) for x in re.findall(r'0x([0-9a-f]{2})',row)))).upper() for row in re.findall(r'\{([^{}]+)\}',block)}
assert ids=={profiles[0]['uuid']}
entry=plistlib.loads((p/'OpenCore-Add.plist').read_bytes());assert entry['BundlePath']=='XeGfxUserptrFix.kext' and entry['ExecutablePath']=='Contents/MacOS/XeGfxUserptrFix' and entry['Enabled']
for root,path in [('kexts','kexts/XeGfxUserptrFix-0.6.0-preview.zip'),('provenance/tested-kext','provenance/XeGfxUserptrTrace-0.6.0-attempt-184.zip')]:
 with zipfile.ZipFile(p/path) as z:
  assert len(z.namelist())==len(set(z.namelist()))
  expected={str(f.relative_to(p/root)) for f in (p/root).rglob('*') if f.is_file() and f.suffix!='.zip'}
  assert {n for n in z.namelist() if '.kext/' in n}==expected
  for n in z.namelist():assert z.read(n)==(p/root/n if '.kext/' in n else p/n).read_bytes()
with zipfile.ZipFile(p/'source/XeGfxUserptrFix-0.6.0-source.zip') as z:
 assert sorted(z.namelist())==sorted(json.loads((p/'package-index.json').read_text())['source_files'])
 for n in z.namelist():assert z.read(n)==(p/n).read_bytes()
print('PASS: complete manifest, two Mach-O identities, exact rename-only source comparison, unchanged ABI/profile guards, OpenCore entry and three archives.')
print('Original artifact hardware-tested in Attempts 184/185. Renamed build hardware capture pending.')

# Independently verify the later exact hardware-tested identity and archive contents.
latest=p/'provenance/trace-0.6.3'
identity=json.loads((latest/'identity.json').read_text())
bundle=latest/'XeGfxUserptrTrace.kext/Contents'
info=plistlib.loads((bundle/'Info.plist').read_bytes())
code=(bundle/'MacOS/XeGfxUserptrTrace').read_bytes()
assert info['CFBundleVersion']==identity['version']=='0.6.3'
assert info['CFBundleIdentifier']=='org.lems-hardware.XeGfxUserptrTrace'
assert hashlib.sha256(code).hexdigest()==identity['sha256']=='459565b4733105a084975e53bdde85aff715904fdddbf1b4f28450b334d4ef4a'
assert struct.unpack_from('<IIII',code)[:2]==(0xfeedfacf,0x01000007)
assert struct.unpack_from('<I',code,12)[0]==11
pos=32; ids=[]
for _ in range(struct.unpack_from('<I',code,16)[0]):
 cmd,size=struct.unpack_from('<II',code,pos)
 assert size>=8 and pos+size<=len(code)
 if cmd==0x1b:
  assert size==24
  ids.append(str(uuid.UUID(bytes=code[pos+8:pos+24])).upper())
 pos+=size
assert ids==[identity['uuid']]==['B49E767B-6527-3C40-B12C-035863E26F8B']
for archive,root in [('XeGfxUserptrTrace-0.6.3-tested.zip','XeGfxUserptrTrace.kext'),('XeGfxUserptrTrace-0.6.3-source.zip','source')]:
 with zipfile.ZipFile(latest/archive) as z:
  names=z.namelist()
  expected={f.relative_to(latest).as_posix() for f in (latest/root).rglob('*') if f.is_file()}
  assert len(names)==len(set(names)) and set(names)==expected
  for name in names: assert z.read(name)==(latest/name).read_bytes()
print('PASS: later Trace 0.6.3 exact tested hash, Mach-O UUID/version and source/binary archives. Pending-work teardown remains unqualified.')
