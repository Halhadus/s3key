#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Prepare ESP32-S3 RSA Digital Signature parameters offline; does not program the device."""
import sys;sys.dont_write_bytecode=True
import argparse,hashlib,hmac,os,struct
from pathlib import Path
from cryptography.hazmat.primitives.asymmetric import rsa
from cryptography.hazmat.primitives.ciphers import Cipher,algorithms,modes
from config import WORKSPACE,workspace_init
from key_store import load_private

def parameters(key,root,iv):
    if not isinstance(key,rsa.RSAPrivateKey) or key.key_size not in (1024,2048,3072,4096) or len(root)!=32 or len(iv)!=16:raise ValueError('Expected RSA-1024/2048/3072/4096, 32-byte DS root and 16-byte IV')
    values=key.private_numbers();n=values.public_numbers.n;length=key.key_size//32-1;tail=struct.pack('<II',-pow(n,-1,1<<32)&0xffffffff,length);operands=b''.join(v.to_bytes(512,'little') for v in (values.d,n,pow(2,2*key.key_size,n)));digest=hashlib.sha256(operands+tail+iv).digest();plain=operands+digest+tail+b'\x08'*8;aes=hmac.digest(root,b'\xff'*32,'sha256');cipher=Cipher(algorithms.AES(aes),modes.CBC(iv)).encryptor();return struct.pack('<I',length)+iv+cipher.update(plain)+cipher.finalize()
def identity(key,root,iv):
    from card import tlv
    public=key.public_key().public_numbers();return tlv(0x90,parameters(key,root,iv))+tlv(0x91,public.n.to_bytes(key.key_size//8,"big"))+tlv(0x92,public.e.to_bytes((public.e.bit_length()+7)//8,"big"))
def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--key',type=Path,required=True);p.add_argument('--root',type=Path,required=True);p.add_argument('--output',type=Path,required=True);a=p.parse_args();workspace_init();out=a.output.resolve()
    if not out.is_relative_to(WORKSPACE):raise SystemExit('DS identity files must be written under workspace')
    key=load_private(a.key);data=identity(key,a.root.read_bytes(),os.urandom(16));out.parent.mkdir(parents=True,exist_ok=True);fd=os.open(out,os.O_WRONLY|os.O_CREAT|os.O_EXCL,0o600)
    with os.fdopen(fd,'wb') as f:f.write(data);f.flush();os.fsync(f.fileno())
    print(out)
if __name__=='__main__':main()
