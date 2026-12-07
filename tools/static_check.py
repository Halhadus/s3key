#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
import ast,subprocess,sys
from config import ROOT,BUILD
from layout import verify_source
def main():
    paths=sorted(p for folder in ('tools','tests') for p in (ROOT/folder).rglob('*.py'))
    for path in paths:ast.parse(path.read_text(),filename=str(path))
    subprocess.run(['sh','-n',str(ROOT/'s3key')],check=True);subprocess.run([sys.executable,str(ROOT/'tools/gen_info.py'),'--check'],check=True);verify_source()
    output=BUILD/'static';output.mkdir(exist_ok=True);names=('storage','objects','smartcard','sealing','transport','ccid','main')
    for name in names:
        flags=['-std=c11','-DHOST_TEST','-fanalyzer','-Wall','-Wextra','-Werror','-Wno-misleading-indentation','-Wno-unused-function','-Wno-unused-variable','-Wno-deprecated-declarations','-I'+str(ROOT/'firmware'),'-I'+str(ROOT/'tests'),'-I'+str(ROOT/'third_party/tinycrypt/include')]
        if name=='storage':flags+=['-I'+str(ROOT/'third_party/mbedtls/include'),'-DMBEDTLS_CONFIG_FILE="mbed_config.h"']
        elif name=='smartcard':flags+=['-I'+str(ROOT/'third_party/mbedtls3/include'),'-DMBEDTLS_CONFIG_FILE="crypto_config.h"']
        elif name=='main':flags+=['-I'+str(ROOT/'tests/sdk')]
        subprocess.run(['gcc',*flags,'-c',str(ROOT/'firmware'/(name+'.c')),'-o',str(output/(name+'.o'))],check=True)
    print('Static checks:',len(paths),'Python files, shell CLI, generated GetInfo, partition layout and',len(names),'GCC analyzer units')
if __name__=='__main__':main()
