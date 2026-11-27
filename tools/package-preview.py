"""Regenerate distribution archives and checksums from the reviewed repository."""
from pathlib import Path
import hashlib,json,zipfile
p=Path(__file__).resolve().parents[1]
def inventory():
 return sorted(f for f in p.rglob('*') if f.is_file() and not any(x in ('.git','build','__pycache__') for x in f.relative_to(p).parts) and f.suffix!='.pyc')
def archive(path,entries):
 with zipfile.ZipFile(path,'w',zipfile.ZIP_DEFLATED) as z:
  for name,f in sorted(entries):
   i=zipfile.ZipInfo(name,(1980,1,1,0,0,0));i.compress_type=zipfile.ZIP_DEFLATED;i.external_attr=0o100644<<16;z.writestr(i,f.read_bytes())
notices=['LICENSE','THIRD-PARTY.md','licenses/LOCAL-SOURCE.txt','licenses/LILU.txt','licenses/APSL-2.0.txt','third-party/libkmod/c_start.c','third-party/libkmod/c_stop.c','docs/hardware-verification.md']
for root,out in [(p/'kexts',p/'kexts/XeGfxUserptrFix-0.6.0-preview.zip'),(p/'provenance/tested-kext',p/'provenance/XeGfxUserptrTrace-0.6.0-attempt-184.zip')]:
 entries=[(str(f.relative_to(root)),f) for f in root.rglob('*') if f.is_file() and f.suffix!='.zip']
 entries += [(n,p/n) for n in notices];archive(out,entries)
index=p/'package-index.json'
if not index.exists():index.write_text('{}\n')
files=[f for f in inventory() if f.suffix!='.zip' and f.name!='SHA256SUMS' and 'kexts' not in f.relative_to(p).parts and 'tested-kext' not in f.relative_to(p).parts]
index.write_text(json.dumps({'source_files':[str(f.relative_to(p)) for f in files]},indent=2)+'\n')
archive(p/'source/XeGfxUserptrFix-0.6.0-source.zip',[(str(f.relative_to(p)),f) for f in files])
(p/'SHA256SUMS').write_text(''.join(hashlib.sha256(f.read_bytes()).hexdigest()+'  '+str(f.relative_to(p))+'\n' for f in inventory() if f.name!='SHA256SUMS'))
print('Generated two binary archives, matching source archive and complete checksums.')
