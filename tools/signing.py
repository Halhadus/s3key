# SPDX-License-Identifier: GPL-3.0-or-later
import hashlib,zlib,os,subprocess,tempfile
def verify_rsa_signature(data,key):
    from cryptography.exceptions import InvalidSignature
    from cryptography.hazmat.primitives import hashes
    from cryptography.hazmat.primitives.asymmetric import padding,utils
    public=key.public_key();numbers=public.public_numbers();digest=hashlib.sha256(data[:-4096]).digest()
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
    from cryptography.hazmat.primitives import serialization
    from cryptography.hazmat.primitives.asymmetric import rsa
    if path.is_symlink() or path.stat().st_mode&0o077:raise ValueError('Signing key must be a private regular file: '+str(path))
    key=serialization.load_pem_private_key(path.read_bytes(),password=None)
    if not isinstance(key,rsa.RSAPrivateKey) or key.key_size!=3072:raise ValueError('Secure Boot signing key must be RSA-3072')
    return key

def sign_images(paths,key_paths,tool):
    keys=[load_key(path) for path in key_paths]
    if keys[0].public_key().public_numbers()==keys[1].public_key().public_numbers():raise ValueError('Secure Boot signing authorities must be distinct')
    for path in paths:
        for key,key_path in zip(keys,key_paths):
            try:verify_rsa_signature(path.read_bytes(),key)
            except ValueError:
                fd,name=tempfile.mkstemp(prefix='signature-',suffix='.bin',dir=path.parent);os.close(fd);candidate=type(path)(name)
                try:
                    subprocess.run([tool,'sign_data','--version','2','--append_signatures','--keyfile',str(key_path),'--output',str(candidate),str(path)],check=True);verify_rsa_signature(candidate.read_bytes(),key);os.replace(candidate,path)
                finally:
                    if candidate.exists():candidate.unlink()
        for key in keys:verify_rsa_signature(path.read_bytes(),key)
