#!/usr/bin/env python3
"""Build a standalone Lilu plugin. SDK and Lilu remain external dependencies."""
from pathlib import Path
import argparse,os,subprocess,shutil,json,hashlib
here=Path(__file__).resolve().parent
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--sdk',type=Path,required=True,help='MacKernelSDK directory')
parser.add_argument('--lilu',type=Path,required=True,help='Lilu.kext/Contents/Resources directory')
parser.add_argument('--clang',type=Path,required=True,help='Darwin-capable clang++ executable')
parser.add_argument('--ld',type=Path,required=True,help='kext-capable ld64 executable')
parser.add_argument('--output',type=Path,default=here/'build')
a=parser.parse_args();out=a.output.resolve();out.mkdir(parents=True,exist_ok=True)
for f in [a.sdk/'Headers/IOKit/IOLib.h',a.sdk/'Library/x86_64/libkmod.a',a.lilu/'Library/plugin_start.cpp',a.clang,a.ld]:
 if not f.is_file():parser.error('Missing dependency: '+str(f))
env=dict(os.environ)
# Toolchain shared-library paths, when needed, come from the caller's environment.
flags=['--target=x86_64-apple-macos10.8','-mkernel','-fno-builtin','-fno-stack-protector','-mno-red-zone','-fno-asynchronous-unwind-tables','-fno-common','-fvisibility=hidden','-nostdinc','-mllvm','-disable-atexit-based-global-dtor-lowering','-isystem',str(a.sdk/'Headers'),'-DKERNEL=1','-DKERNEL_PRIVATE=1','-O2','-std=c++14','-fapple-kext','-fno-exceptions','-fno-rtti','-fno-use-cxa-atexit','-fno-register-global-dtors-with-atexit','-nostdinc++','-I',str(a.lilu),'-I',str(here/'src'),'-DDEBUG=0','-DMODULE_VERSION=0.6.0','-DPRODUCT_NAME=XeGfxUserptrFix','-Wall','-Wextra','-Wno-unused-parameter']
commands=[]
def run(cmd,name):
 commands.append([str(x) for x in cmd]);r=subprocess.run(cmd,env=env,capture_output=True,text=True);(out/name).write_text(r.stdout+r.stderr)
 if r.returncode:raise RuntimeError(name+' failed: '+r.stderr)
objects=[]
for name,src in [('kern_userptr',here/'src/kern_userptr.cpp'),('kern_start',here/'src/kern_start.cpp'),('plugin_start',a.lilu/'Library/plugin_start.cpp')]:
 obj=out/(name+'.o');run([a.clang,*flags,'-c',src,'-o',obj],name+'.log');objects.append(obj)
info=out/'module_info.cpp';info.write_text('''#include <mach/mach_types.h>
extern "C" kern_return_t _start(kmod_info_t *,void *);
extern "C" kern_return_t _stop(kmod_info_t *,void *);
extern "C" kern_return_t XeGfxUserptrFix_kern_start(kmod_info_t *,void *);
extern "C" kern_return_t XeGfxUserptrFix_kern_stop(kmod_info_t *,void *);
extern "C" {
KMOD_EXPLICIT_DECL(org.lems-hardware.XeGfxUserptrFix,"0.6.0",_start,_stop)
__private_extern__ kmod_start_func_t *_realmain=XeGfxUserptrFix_kern_start;
__private_extern__ kmod_stop_func_t *_antimain=XeGfxUserptrFix_kern_stop;
}
''');obj=out/'module_info.o';run([a.clang,*flags,'-c',info,'-o',obj],'module_info.log');objects.append(obj)
kext=out/'XeGfxUserptrFix.kext/Contents';(kext/'MacOS').mkdir(parents=True,exist_ok=True)
run([a.ld,'-arch','x86_64','-kext','-static','-undefined','dynamic_lookup','-macosx_version_min','10.8','-o',kext/'MacOS/XeGfxUserptrFix',*objects,a.sdk/'Library/x86_64/libkmod.a'],'link.log')
shutil.copyfile(here/'Info.plist',kext/'Info.plist')
(out/'commands.json').write_text(json.dumps(commands,indent=2)+'\n')
inputs=[*sorted((here/'src').glob('*')),here/'Info.plist',here/'build.py',a.lilu/'Library/plugin_start.cpp',a.sdk/'Library/x86_64/libkmod.a']
(out/'input-hashes.json').write_text(json.dumps({str(p):hashlib.sha256(p.read_bytes()).hexdigest() for p in inputs},indent=2)+'\n')
print(kext.parent)
