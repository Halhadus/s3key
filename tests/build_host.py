#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
import hashlib,os,subprocess,sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
from config import BUILD,workspace_init

def build(sanitize=False,**options):
    if any(options.values()): raise ValueError('Unsupported native build options')
    workspace_init();out=BUILD/('host-asan' if sanitize else 'host');out.mkdir(exist_ok=True);target=out/'libkey.so';fw=ROOT/'source';tp=ROOT/'third_party'
    flags=['-std=c11','-g','-O1','-Wall','-Wextra','-Wno-misleading-indentation','-Wno-deprecated-declarations','-Wno-unused-variable','-Wno-unused-function','-fPIC','-shared','-fsanitize=address,undefined' if sanitize else '-fsanitize=undefined','-DHOST_TEST','-DBR_LE_UNALIGNED=0','-DBR_BE_UNALIGNED=0','-DMBEDTLS_CONFIG_FILE="mbed_config.h"','-Wl,--wrap=mbedtls_sha256_starts_ret','-Wl,--wrap=mbedtls_sha256_update_ret','-Wl,--wrap=mbedtls_sha256_finish_ret','-Wl,--wrap=hash256','-Wl,--wrap=crypto_ed25519_sign']
    for folder in (fw,ROOT/'tests',tp/'mbedtls/include',tp/'tinycrypt/include',tp/'monocypher',tp/'bearssl',tp/'bearssl/inc'):flags+=['-I'+str(folder)]
    sources=[fw/(n+'.c') for n in ('codec','sealing','storage','credentials','ctap','u2f','credential_signing','sha256_bridge','arkg')]+[ROOT/'tests'/(n+'.c') for n in ('host','reference_crypto','reference_ccm','reference_cipher','reference_service','aes_alt')]
    sources += [tp/'monocypher'/(n+'.c') for n in ('monocypher','monocypher-ed25519')]+[tp/'mbedtls/library'/(n+'.c') for n in ('sha256','aes','ccm','constant_time')]+[tp/'tinycrypt/source'/(n+'.c') for n in ('hmac','hmac_prng','utils')]+[tp/'bearssl'/(n+'.c') for n in ('aes_ct','aes_ct_enc','aes_ct_dec','aes_ct_cbcenc','aes_ct_cbcdec')]
    headers=b''.join(p.read_bytes() for folder in (fw,ROOT/'tests',tp) for p in sorted(folder.rglob('*')) if p.suffix in ('.h','.inc'))
    cache=out/'cache';cache.mkdir(exist_ok=True)
    options=[f for f in flags if f!='-shared']
    def compile_one(source):
        digest=hashlib.sha256(source.read_bytes()+headers+repr(options).encode()).hexdigest();obj=cache/(source.stem+'-'+digest[:20]+'.o')
        if not obj.exists():subprocess.run(['cc',*options,'-c',str(source),'-o',str(obj)],check=True)
        return obj
    with ThreadPoolExecutor(max_workers=4) as pool:objects=list(pool.map(compile_one,sources))
    signature=hashlib.sha256(repr([str(p) for p in objects]).encode()).hexdigest();stamp=target.with_suffix('.sha256')
    if not target.exists() or not stamp.exists() or stamp.read_text()!=signature:
        subprocess.run(['cc',*flags,*map(str,objects),'-Wl,--no-undefined','-lcrypto','-o',str(target)],check=True);stamp.write_text(signature)
    return target
if __name__=='__main__':print(build())
