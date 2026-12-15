# SPDX-License-Identifier: GPL-3.0-or-later
import hashlib,subprocess
from concurrent.futures import ThreadPoolExecutor
from build_host import ROOT
from config import BUILD,workspace_init
from target import CRYPTO

def build(sanitize=False):
    workspace_init();out=BUILD/('crypto-asan' if sanitize else 'crypto');out.mkdir(exist_ok=True);target=out/'libservice.so';crypto=ROOT/'third_party/mbedtls3';fw=ROOT/'source';tp=ROOT/'third_party'
    flags=['-std=c11','-O1','-g','-fPIC','-fsanitize=address,undefined' if sanitize else '-fsanitize=undefined','-Wno-misleading-indentation','-DMBEDTLS_CONFIG_FILE="crypto_config.h"','-DBR_LE_UNALIGNED=0','-DBR_BE_UNALIGNED=0']
    for folder in (ROOT/'tests',crypto/'include',crypto/'library',fw,tp/'monocypher',tp/'bearssl',tp/'bearssl/inc'):flags+=['-I'+str(folder)]

    sources=[crypto/'library'/(n+'.c') for n in CRYPTO]+[fw/(n+'.c') for n in ('codec','crypto_service','arkg','smartcard','objects','vault_store','vault','card_keys','card_ds','openpgp','piv','oath','ccid')]+[ROOT/'tests/service_model.c',ROOT/'tests/card_model.c',ROOT/'tests/ds_model.c',tp/'monocypher/monocypher.c',tp/'monocypher/monocypher-ed25519.c']+[tp/'bearssl'/(n+'.c') for n in ('aes_ct','aes_ct_enc','aes_ct_dec','aes_ct_cbcenc','aes_ct_cbcdec')]
    headers=b''.join(p.read_bytes() for folder in (crypto/'include',crypto/'library',fw,ROOT/'tests',tp/'monocypher',tp/'bearssl') for p in sorted(folder.rglob('*')) if p.suffix in ('.h','.inc'))
    def compile_one(source):
        digest=hashlib.sha256(source.read_bytes()+headers+repr(flags).encode()).hexdigest();obj=out/(source.stem+'-'+digest[:20]+'.o')
        if not obj.exists():subprocess.run(['cc',*flags,'-c',str(source),'-o',str(obj)],check=True)
        return obj
    with ThreadPoolExecutor(max_workers=4) as pool:objects=list(pool.map(compile_one,sources))
    signature=hashlib.sha256(repr([str(p) for p in objects]).encode()).hexdigest();target=out/('libservice-'+signature[:20]+'.so');stamp=target.with_suffix('.sha256')
    if not target.exists() or not stamp.exists() or stamp.read_text()!=signature:
        subprocess.run(['cc','-shared','-fsanitize=address,undefined' if sanitize else '-fsanitize=undefined',*map(str,objects),'-Wl,--no-undefined','-Wl,-Bsymbolic','-lcrypto','-o',str(target)],check=True);stamp.write_text(signature)
    return target
