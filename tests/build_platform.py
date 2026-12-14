# SPDX-License-Identifier: GPL-3.0-or-later
import hashlib,json,subprocess
from concurrent.futures import ThreadPoolExecutor
from target import HARDWARE_INCLUDES
from config import ROOT,BUILD,workspace_init
from target import CRYPTO

def build(sanitize=False):
    workspace_init();out=BUILD/'register-model';out.mkdir(exist_ok=True);flags=['-std=gnu17','-O1','-g','-shared','-fPIC','-ffunction-sections','-fdata-sections','-Wno-misleading-indentation','-Wno-deprecated-declarations','-DMBEDTLS_ALLOW_PRIVATE_ACCESS=','-DMBEDTLS_CONFIG_FILE="crypto_config.h"','-DS3KEY_REGISTER_MODEL','-DBR_LE_UNALIGNED=0','-DBR_BE_UNALIGNED=0','-DSOC_MMU_PAGE_SIZE=65536','-DSOC_XTAL_FREQ_MHZ=40','-fsanitize=undefined'];folders=['tests/register_soc','source','source/config','third_party/mbedtls3/include','third_party/mbedtls3/library','third_party/monocypher','third_party/bearssl','third_party/bearssl/inc',*HARDWARE_INCLUDES];flags+=['-I'+str(ROOT/p) for p in folders];flags+=['-fsanitize=address'] if sanitize else []
    sources=['third_party/mbedtls3/library/'+n+'.c' for n in CRYPTO]+['source/'+n+'.c' for n in ('crypto_accel','mpi','clock','gpio','efuse','temperature','touch_hw','led_hw','usb_phy','entropy','external_memory','control_protection','accelerator','protection')]+['source/'+n+'.c' for n in ('codec','crypto_service','arkg')]+['tests/service_model.c','tests/register_model.c']+['third_party/monocypher/'+n+'.c' for n in ('monocypher','monocypher-ed25519')]+['third_party/bearssl/'+n+'.c' for n in ('aes_ct','aes_ct_enc','aes_ct_dec','aes_ct_cbcenc','aes_ct_cbcdec')]
    headers=b''.join(p.read_bytes() for folder in folders for p in sorted((ROOT/folder).rglob('*.h')))
    def compile(source):
        extra=['-Dmbedtls_mpi_exp_mod=s3_mpi_exp_sw','-Dmbedtls_mpi_mul_mpi=s3_mpi_mul_sw'] if source=='third_party/mbedtls3/library/bignum.c' else [];digest=hashlib.sha256((ROOT/source).read_bytes()+headers+repr(flags+extra).encode()).hexdigest();obj=out/(Path(source).stem+'-'+digest[:20]+'.o')
        if not obj.exists():subprocess.run(['cc',*flags,*extra,'-c',str(ROOT/source),'-o',str(obj)],check=True)
        return str(obj)
    from pathlib import Path
    with ThreadPoolExecutor(max_workers=4) as pool:objects=list(pool.map(compile,sources))
    link_flags=['-shared','-Wl,-Bsymbolic-functions','-Wl,--no-undefined','-Wl,--gc-sections'];digest=hashlib.sha256(repr((objects,link_flags)).encode()).hexdigest();target=out/('libplatform-'+digest[:20]+'.so')
    if not target.exists():subprocess.run(['cc',*link_flags,*objects,'-lcrypto','-fsanitize=address,undefined' if sanitize else '-fsanitize=undefined','-o',str(target)],check=True)
    return target
