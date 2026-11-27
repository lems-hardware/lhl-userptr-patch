from pathlib import Path
import subprocess,os
p=Path(__file__).resolve().parents[1];out=p/'build/host-tests';out.mkdir(parents=True,exist_ok=True)
for name in ['test-flat-sg','test-userptr-mapping','test-profiles']:
 exe=out/name
 subprocess.run([os.environ.get('CXX','c++'),'-std=c++14','-Wall','-Wextra','-Werror','-include','initializer_list','-I',str(p/'src'),str(p/'tests'/(name+'.cpp')),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)
print('PASS: host memory lifecycle, SG boundaries, budgets and supported-header fixtures. No hardware exercised.')
