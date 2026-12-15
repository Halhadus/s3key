#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
import sys;sys.dont_write_bytecode=True
import argparse,fnmatch,hashlib,os,re,tarfile
from pathlib import Path
from config import ROOT,WORKSPACE,workspace_init

def client_generated(path):
    relative=path.relative_to(ROOT/'client');parts=relative.parts
    if any(part in ('.git','__pycache__') for part in parts):return True
    if parts[0] in ('workspace','.dart_tool','.pub','.pub-cache','build','coverage','.idea','pkg','src'):return True
    if len(parts)>1 and parts[0]=='debian' and (parts[1] in ('.debhelper','s3key-client','tmp','files','debhelper-build-stamp') or any(fnmatch.fnmatch(parts[-1],pattern) for pattern in ('*.debhelper','*.debhelper.log','*.substvars'))):return True
    if relative.as_posix() in ('.packages','.flutter-plugins','.flutter-plugins-dependencies','platforms/android/local.properties','platforms/android/key.properties'):return True
    if len(parts)>2 and parts[:2]==('platforms','android') and parts[2] in ('.gradle','keystore'):return True
    return any(fnmatch.fnmatch(parts[-1],pattern) for pattern in ('*.pyc','*.iml','*.pkg.tar.*','*.src.tar.*','*.deb','*.ddeb','*.udeb','*.build','*.buildinfo','*.changes','*.dsc','*.debian.tar.*','*.orig.tar.*'))
def client_files():
    for folder,dirs,names in os.walk(ROOT/'client'):
        parent=Path(folder);dirs[:]=[name for name in dirs if not client_generated(parent/name)]
        for name in dirs:
            if (parent/name).is_symlink():raise SystemExit('Package refuses symlink: '+str(parent/name))
        for name in sorted(names):
            path=parent/name
            if not client_generated(path):yield path

def main():
    p=argparse.ArgumentParser();p.add_argument('--output',type=Path);a=p.parse_args();workspace_init();version=re.search(r'^#define VERSION "([0-9]+\.[0-9]+\.[0-9]+)"$',(ROOT/'source/release.h').read_text(),re.M)[1];output=a.output or WORKSPACE/'packages'/('s3key-'+version+'-source.tar.gz')
    if output.resolve().is_relative_to(ROOT) and not output.resolve().is_relative_to(WORKSPACE):raise ValueError('Source package output must be in workspace or outside the checkout')
    output.parent.mkdir(parents=True,exist_ok=True)
    roots=('.github','source','tools','tests','docs','third_party','licenses','client')
    names=('s3key','CMakeLists.txt','Makefile','LICENSE','NOTICE','README.md','SECURITY.md','CONTRIBUTING.md','SOURCES.md','requirements.txt','partitions.csv','.gitignore')
    files=[ROOT/name for name in names if (ROOT/name).is_file()]
    for name in roots:
        for path in client_files() if name=='client' else sorted((ROOT/name).rglob('*')):
            if path.is_symlink():raise SystemExit('Package refuses symlink: '+str(path))
            if path.is_file() and '__pycache__' not in path.parts and not path.name.endswith(('.pyc','.o','.so')):files.append(path)
    with tarfile.open(output,'w:gz') as tar:
        for path in files:
            if path.is_symlink():raise SystemExit('Package refuses symlink: '+str(path))
            if path.resolve()==output.resolve():continue
            tar.add(path,arcname='s3key/'+str(path.relative_to(ROOT)),recursive=False)
    checksum=hashlib.sha256(output.read_bytes()).hexdigest();output.with_suffix(output.suffix+'.sha256').write_text(checksum+'  '+output.name+'\n');print(output);print(checksum)
if __name__=='__main__':main()
