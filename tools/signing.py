# SPDX-License-Identifier: GPL-3.0-or-later
import hashlib,zlib,os,subprocess,tempfile
from pathlib import Path
from key_store import load_private
def verify_rsa_signature(data,key):
    from cryptography.exceptions import InvalidSignature
    from cryptography.hazmat.primitives import hashes
    from cryptography.hazmat.primitives.asymmetric import padding,utils
    public=key.public_key() if hasattr(key,"public_key") else key;numbers=public.public_numbers();digest=hashlib.sha256(data[:-4096]).digest()
    for i in range(3):
        block=data[-4096+1216*i:len(data)-4096+1216*(i+1)]
        if block[:4]!=b'\xe7\x02\x00\x00' or zlib.crc32(block[:1196])!=int.from_bytes(block[1196:1200],'little') or block[4:36]!=digest:continue
        if int.from_bytes(block[36:420],'little')!=numbers.n or int.from_bytes(block[420:424],'little')!=numbers.e:continue
        if int.from_bytes(block[424:808],'little')!=pow(2,6144,numbers.n) or int.from_bytes(block[808:812],'little')!=(-pow(numbers.n,-1,1<<32))&0xffffffff:continue
        try:public.verify(block[812:1196][::-1],digest,padding.PSS(mgf=padding.MGF1(hashes.SHA256()),salt_length=32),utils.Prehashed(hashes.SHA256()))
        except InvalidSignature:continue
        return hashlib.sha256(block[36:812]).hexdigest()
    raise ValueError('No valid RSA-PSS bootloader block binds this key and the ROM hardware parameters')
def load_key(path):
    from cryptography.hazmat.primitives.asymmetric import rsa
    key=load_private(path)
    if not isinstance(key,rsa.RSAPrivateKey) or key.key_size!=3072:raise ValueError('Secure Boot signing key must be RSA-3072')
    return key

def sign_images(paths,key_paths,tool,keys=None):
    from cryptography.hazmat.primitives import serialization,hashes
    from cryptography.hazmat.primitives.asymmetric import padding,utils
    from config import WORKSPACE,workspace_init
    keys=keys if keys is not None else [load_key(path) for path in key_paths]
    if len(keys)!=2:raise ValueError('Exactly two Secure Boot signers are required')
    if keys[0].public_key().public_numbers()==keys[1].public_key().public_numbers():raise ValueError('Secure Boot signing authorities must be distinct')
    for path in paths:
        data=path.read_bytes();valid=[]
        for key in keys:
            try:verify_rsa_signature(data,key);valid.append(True)
            except ValueError:valid.append(False)
        if all(valid):continue
        if any(valid):data=data[:-4096]
        data+=b'\xff'*(-len(data)%4096);workspace_init()
        with tempfile.TemporaryDirectory(prefix='sign-',dir=WORKSPACE/'env/tmp') as temporary:
            folder=Path(temporary);source=folder/'image.bin';source.write_bytes(data);publics=[];signatures=[]
            digest=hashlib.sha256(data).digest()
            for index,key in enumerate(keys):
                public=folder/('public-'+str(index)+'.pem');public.write_bytes(key.public_key().public_bytes(serialization.Encoding.PEM,serialization.PublicFormat.SubjectPublicKeyInfo));publics.append(str(public))
                signature=folder/('signature-'+str(index)+'.bin');signature.write_bytes(key.sign(digest,padding.PSS(mgf=padding.MGF1(hashes.SHA256()),salt_length=32),utils.Prehashed(hashes.SHA256())));signatures.append(str(signature))
            candidate=folder/'signed.bin';subprocess.run([tool,'sign_data','--version','2','--signature',*signatures,'--pub-key',*publics,'--output',str(candidate),str(source)],check=True)
            signed=candidate.read_bytes()
            for key in keys:verify_rsa_signature(signed,key)
            fd,name=tempfile.mkstemp(prefix='signed-',suffix='.bin',dir=path.parent)
            try:
                with os.fdopen(fd,'wb') as stream:stream.write(signed);stream.flush();os.fsync(stream.fileno())
                os.replace(name,path)
            finally:
                if os.path.exists(name):os.unlink(name)
