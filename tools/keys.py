#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
import sys;sys.dont_write_bytecode=True
import os
from cryptography.hazmat.primitives.asymmetric import ec,rsa
from config import WORKSPACE,workspace_init
from key_store import load_private,new_passphrase,create_private

def main():
    workspace_init();os.chmod(WORKSPACE/'keys',0o700);password=None
    for name,generate in [('update-owner.pem',lambda:ec.generate_private_key(ec.SECP256R1())),('secure-boot.pem',lambda:rsa.generate_private_key(public_exponent=65537,key_size=3072)),('secure-boot-standby.pem',lambda:rsa.generate_private_key(public_exponent=65537,key_size=3072))]:
        path=WORKSPACE/'keys'/name
        if path.exists():
            if path.is_symlink() or path.stat().st_mode&0o077:raise ValueError('Signing key must be a private regular file: '+str(path))
            key=load_private(path)
            if name=='update-owner.pem':valid=isinstance(key,ec.EllipticCurvePrivateKey) and isinstance(key.curve,ec.SECP256R1)
            else:valid=isinstance(key,rsa.RSAPrivateKey) and key.key_size==3072
            if not valid:raise ValueError('Wrong signing key type: '+str(path))
            continue
        if password is None:password=new_passphrase()
        key=generate();create_private(path,key,password)
        print(path)
if __name__=='__main__':main()
