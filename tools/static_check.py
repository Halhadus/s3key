#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
import ast,subprocess,sys
from config import ROOT,BUILD
from layout import verify_source
from hardware import verify_efuse_table
def main():
    verify_efuse_table()
    paths=sorted(p for folder in ('tools','tests') for p in (ROOT/folder).rglob('*.py'))
    for path in paths:ast.parse(path.read_text(),filename=str(path))
    subprocess.run(['sh','-n',str(ROOT/'s3key')],check=True);subprocess.run([sys.executable,str(ROOT/'tools/gen_info.py'),'--check'],check=True);verify_source()
    output=BUILD/'static';output.mkdir(exist_ok=True);names=('storage','objects','smartcard','vault','sealing','transport','ccid','main','power','touch','presence','led','usb_app','boot_selection','external_memory','control_protection','card_ds')
    for name in names:
        flags=['-std=c11','-DHOST_TEST','-fanalyzer','-Wall','-Wextra','-Werror','-Wno-misleading-indentation','-Wno-unused-function','-Wno-unused-variable','-Wno-deprecated-declarations','-I'+str(ROOT/'source'),'-I'+str(ROOT/'tests'),'-I'+str(ROOT/'third_party/tinycrypt/include')]
        if name=='storage':flags+=['-I'+str(ROOT/'third_party/mbedtls/include'),'-DMBEDTLS_CONFIG_FILE="mbed_config.h"']
        elif name in ('smartcard','card_ds','vault'):flags+=['-I'+str(ROOT/'third_party/mbedtls3/include'),'-DMBEDTLS_CONFIG_FILE="crypto_config.h"']
        elif name=='main':pass
        elif name in ('power','led'):flags+=['-I'+str(ROOT/'tests/stubs/platform'),'-DCONFIG_S3KEY_RGB_GPIO=21','-DCONFIG_S3KEY_RGB_GRB=0']
        elif name=='touch':flags+=['-I'+str(ROOT/'tests/stubs/touch')]
        elif name=='presence':flags+=['-I'+str(ROOT/'tests/stubs/platform')]
        elif name=='usb_app':flags=['-I'+str(ROOT/'tests/stubs/usb'),'-I'+str(ROOT/'tests/stubs/platform'),*flags]
        if name in ('external_memory','control_protection'):flags+=['-DS3KEY_REGISTER_MODEL','-I'+str(ROOT/'source/config'),'-I'+str(ROOT/'source/include')]
        if name=='boot_selection':flags[0]='-std=gnu17';flags+=['-I'+str(ROOT/'source/bootloader'),'-I'+str(ROOT/'source/include'),'-Wno-int-to-pointer-cast']
        source=ROOT/('source/bootloader/selection.c' if name=='boot_selection' else 'source/'+name+'.c')
        subprocess.run(['gcc',*flags,'-c',str(source),'-o',str(output/(name+'.o'))],check=True)
    print('Static checks:',len(paths),'Python files, shell CLI, generated GetInfo, partition layout and',len(names),'GCC analyzer units')
if __name__=='__main__':main()
