#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
import sys;sys.dont_write_bytecode=True
import argparse,subprocess
from config import WORKSPACE,BUILD,workspace_init

def main():
    from layout import verify_source
    verify_source()
    p=argparse.ArgumentParser();p.add_argument('action',nargs='?',default='build',choices=['build','menuconfig','size']);a=p.parse_args();workspace_init()
    if a.action=='menuconfig':
        from board_config import configure
        configure();return
    from toolchain import compiler
    if a.action=='size':
        cc=compiler();subprocess.run([str(cc.with_name(cc.name.removesuffix('gcc')+'size')),str(BUILD/'firmware/s3key.elf')],check=True);return
    owner=WORKSPACE/'keys/update-owner.pem';boot=WORKSPACE/'keys/secure-boot.pem';standby=WORKSPACE/'keys/secure-boot-standby.pem'
    if not owner.exists() or not boot.exists() or not standby.exists():raise SystemExit('Run workspace/env/python/bin/python tools/keys.py first')
    from signing import load_key
    signing_keys=[load_key(path) for path in (boot,standby)];authorities=[key.public_key().public_numbers() for key in signing_keys]
    if authorities[0]==authorities[1]:raise ValueError("Secure Boot signing authorities must be distinct")
    from cryptography.hazmat.primitives import serialization
    from cryptography.hazmat.primitives.asymmetric import ec
    if owner.is_symlink() or owner.stat().st_mode&0o077:raise ValueError('Owner key must be a private regular file')
    from key_store import load_private
    k=load_private(owner)
    if not isinstance(k,ec.EllipticCurvePrivateKey) or not isinstance(k.curve,ec.SECP256R1):raise SystemExit('Owner key must be P-256')
    raw=k.public_key().public_bytes(serialization.Encoding.X962,serialization.PublicFormat.UncompressedPoint)[1:];generated=BUILD/'firmware'/'generated';generated.mkdir(parents=True,exist_ok=True)
    (generated/'owner_key.h').write_text('#pragma once\nconst uint8_t owner_public_key[64]={'+','.join(map(str,raw))+'};\n')
    from target import build,images
    build(compiler(),generated);images(compiler());build=BUILD/'firmware'
    if a.action=='build':
        from signing import sign_images
        from toolchain import host_tool
        sign_images([build/'bootloader/bootloader.bin',build/'s3key.bin'],[boot,standby],host_tool('espsecure.py'),signing_keys)
        from verify_build import verify
        verify(build,signing_keys)
if __name__=='__main__':
    try:main()
    except RuntimeError as error:raise SystemExit(str(error))
    except subprocess.CalledProcessError as error:raise SystemExit(error.returncode)
