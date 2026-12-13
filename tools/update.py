#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
import sys;sys.dont_write_bytecode=True
import argparse,hashlib,struct
from pathlib import Path
from cryptography.hazmat.primitives import hashes
from cryptography.hazmat.primitives.asymmetric import ec,utils
from config import WORKSPACE
from key_store import load_private
MAGIC=b'S3U1'
def bundle(image,key,version):
    data=MAGIC+struct.pack('<III',len(image),version,0)+hashlib.sha256(image).digest();r,s=utils.decode_dss_signature(key.sign(data,ec.ECDSA(hashes.SHA256())));return data+r.to_bytes(32,'big')+s.to_bytes(32,'big')+image

def validate(data,public):
    if len(data)<112 or data[:4]!=MAGIC or data[12:16]!=bytes(4) or struct.unpack_from('<I',data,4)[0]!=len(data)-112 or hashlib.sha256(data[112:]).digest()!=data[16:48]:raise ValueError('Invalid update bundle')
    signature=utils.encode_dss_signature(int.from_bytes(data[48:80],'big'),int.from_bytes(data[80:112],'big'));public.verify(signature,data[:48],ec.ECDSA(hashes.SHA256()));return data

def main():
    p=argparse.ArgumentParser();p.add_argument('image',type=Path);p.add_argument('--version',required=True);p.add_argument('--key',type=Path,default=WORKSPACE/'keys/update-owner.pem');p.add_argument('--output',type=Path,required=True);a=p.parse_args();parts=list(map(int,a.version.split('.')))
    if len(parts)!=3 or any(x<0 or x>255 for x in parts):raise SystemExit('Invalid version')
    if a.output.resolve() in (a.image.resolve(),a.key.resolve()):raise ValueError('Update output must not overwrite its input image or signing key')
    if a.key.is_symlink() or a.key.stat().st_mode&0o077:raise ValueError('Update-owner key must be a private regular file')
    from recovery import validate_application
    image=a.image.read_bytes();validate_application(image)
    if image[48:80].split(b'\0',1)[0]!=a.version.encode():raise ValueError('Update version must match the application descriptor')
    key=load_private(a.key)
    if not isinstance(key,ec.EllipticCurvePrivateKey) or not isinstance(key.curve,ec.SECP256R1):raise ValueError('Update-owner key must be P-256')
    data=bundle(image,key,(parts[0]<<16)|(parts[1]<<8)|parts[2]);validate(data,key.public_key());a.output.parent.mkdir(parents=True,exist_ok=True);a.output.write_bytes(data);print(a.output)
if __name__=='__main__':main()
