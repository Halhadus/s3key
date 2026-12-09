# SPDX-License-Identifier: GPL-3.0-or-later
import getpass,os
from cryptography.hazmat.primitives import serialization

def load_private(path):
    if path.is_symlink() or not path.is_file() or path.stat().st_mode&0o077:raise ValueError('Private key requires a regular file with mode 0600: '+str(path))
    data=path.read_bytes()
    if not data.startswith(b'-----BEGIN ENCRYPTED PRIVATE KEY-----\n'):raise ValueError('Encrypted PKCS#8 private key required: '+str(path))
    password=getpass.getpass('Passphrase for '+path.name+': ').encode()
    if not password:raise ValueError('Private key passphrase must not be empty')
    return serialization.load_pem_private_key(data,password)

def new_passphrase():
    password=getpass.getpass('Signing key passphrase: ').encode()
    if len(password)<12 or password!=getpass.getpass('Repeat passphrase: ').encode():raise ValueError('Use matching passphrases of at least 12 bytes')
    return password

def create_private(path,key,password):
    data=key.private_bytes(serialization.Encoding.PEM,serialization.PrivateFormat.PKCS8,serialization.BestAvailableEncryption(password));fd=os.open(path,os.O_WRONLY|os.O_CREAT|os.O_EXCL,0o600)
    with os.fdopen(fd,'wb') as stream:stream.write(data);stream.flush();os.fsync(stream.fileno())
