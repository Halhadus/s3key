#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
import sys;sys.dont_write_bytecode=True
import argparse,os,subprocess,sys
from pathlib import Path
from config import ROOT,WORKSPACE,BUILD,workspace_init,workspace_environment

def main():
    from layout import verify_source
    verify_source()
    p=argparse.ArgumentParser();p.add_argument('action',nargs='?',default='build',choices=['build','menuconfig','size']);a=p.parse_args();workspace_init()
    owner=WORKSPACE/'keys/update-owner.pem';boot=WORKSPACE/'keys/secure-boot.pem';standby=WORKSPACE/'keys/secure-boot-standby.pem'
    if not owner.exists() or not boot.exists() or not standby.exists():raise SystemExit('Run workspace/env/python/bin/python tools/keys.py first')
    from signing import load_key
    authorities=[load_key(path).public_key().public_numbers() for path in (boot,standby)]
    if authorities[0]==authorities[1]:raise ValueError("Secure Boot signing authorities must be distinct")
    from cryptography.hazmat.primitives import serialization
    from cryptography.hazmat.primitives.asymmetric import ec
    if owner.is_symlink() or owner.stat().st_mode&0o077:raise ValueError('Owner key must be a private regular file')
    k=serialization.load_pem_private_key(owner.read_bytes(),password=None)
    if not isinstance(k,ec.EllipticCurvePrivateKey) or not isinstance(k.curve,ec.SECP256R1):raise SystemExit('Owner key must be P-256')
    raw=k.public_key().public_bytes(serialization.Encoding.X962,serialization.PublicFormat.UncompressedPoint)[1:];generated=BUILD/'firmware'/'generated';generated.mkdir(parents=True,exist_ok=True)
    (generated/'owner_key.h').write_text('#pragma once\nconst uint8_t owner_public_key[64]={'+','.join(map(str,raw))+'};\n')
    config=generated/'signing.defaults';config.write_text('CONFIG_SECURE_BOOT_SIGNING_KEY="'+str(boot)+'"\n')
    from sdk import sdk_path,environment
    sdk=sdk_path();env=environment();env['S3KEY_GENERATED']=str(generated);env['IDF_COMPONENT_MANAGER']='0'
    existing=BUILD/'firmware'/'sdkconfig'
    if existing.exists():
        overlay=(ROOT/'sdkconfig.defaults').read_text()+config.read_text();names={line.split('=',1)[0] for line in overlay.splitlines() if line.startswith('CONFIG_')}
        original=existing.read_text().splitlines();retained=[line for line in original if not any(line.startswith(name+'=') or line=='# '+name+' is not set' for name in names)];existing.write_text('\n'.join(retained)+'\n'+overlay)
    defaults=';'.join(map(str,[ROOT/'sdkconfig.defaults',config]));build=BUILD/'firmware'
    idf_python=Path(env['IDF_PYTHON_ENV_PATH'])/'bin/python'
    args=[str(idf_python),str(sdk/'tools/idf.py'),'-C',str(ROOT),'-B',str(build),'-DSDKCONFIG='+str(build/'sdkconfig'),'-DSDKCONFIG_DEFAULTS='+defaults,'-DS3KEY_GENERATED='+str(generated),a.action]
    subprocess.run(args,env=env,cwd=WORKSPACE/'env',check=True)
    if a.action=='build':
        from signing import sign_images
        from provision import sdk_tool
        sign_images([build/'bootloader/bootloader.bin',build/'s3key.bin'],[boot,standby],sdk_tool('espsecure.py'))
        from verify_build import verify
        verify(build)
if __name__=='__main__':
    try:main()
    except RuntimeError as error:raise SystemExit(str(error))
