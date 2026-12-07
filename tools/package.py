#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
import sys;sys.dont_write_bytecode=True
import argparse,hashlib,json,re,tarfile
from pathlib import Path
from config import ROOT,WORKSPACE,workspace_init

def main():
    p=argparse.ArgumentParser();p.add_argument('--output',type=Path);a=p.parse_args();workspace_init();version=re.search(r'^#define VERSION "([0-9]+\.[0-9]+\.[0-9]+)"$',(ROOT/'firmware/release.h').read_text(),re.M)[1];output=a.output or WORKSPACE/'packages'/('s3key-'+version+'-source.tar.gz')
    if output.resolve().is_relative_to(ROOT) and not output.resolve().is_relative_to(WORKSPACE):raise ValueError('Source package output must be in workspace or outside the checkout')
    output.parent.mkdir(parents=True,exist_ok=True)
    roots=('.github','bootloader_components','firmware','components','tools','tests','docs','third_party')
    names=('s3key','CMakeLists.txt','Makefile','LICENSE','NOTICE','README.md','SECURITY.md','CONTRIBUTING.md','SOURCES.md','requirements.txt','sdkconfig.defaults','partitions.csv','.gitignore')
    files=[ROOT/name for name in names if (ROOT/name).is_file()]
    for name in roots:
        for path in sorted((ROOT/name).rglob('*')):
            if path.is_symlink():raise SystemExit('Package refuses symlink: '+str(path))
            if path.is_file() and '__pycache__' not in path.parts and not path.name.endswith(('.pyc','.o','.so')):files.append(path)
    with tarfile.open(output,'w:gz') as tar:
        for path in files:
            if path.is_symlink():raise SystemExit('Package refuses symlink: '+str(path))
            if path.resolve()==output.resolve():continue
            tar.add(path,arcname='s3key/'+str(path.relative_to(ROOT)),recursive=False)
    checksum=hashlib.sha256(output.read_bytes()).hexdigest();output.with_suffix(output.suffix+'.sha256').write_text(checksum+'  '+output.name+'\n');print(output);print(checksum)
if __name__=='__main__':main()
