# SPDX-License-Identifier: GPL-3.0-or-later
import hashlib,json,shlex,subprocess
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from config import ROOT,BUILD
CRYPTO='aes asn1parse asn1write bignum bignum_core block_cipher ccm cipher cipher_wrap cmac constant_time des ecdh ecdsa ecp ecp_curves gcm hkdf md oid platform_util rsa rsa_alt_helpers sha1 sha256 sha512'.split()
API='s3_ec_size s3_ec_generate s3_ec_public s3_ec_sign s3_ec_verify s3_ecdh s3_scalar_reduce s3_scalar_add s3_modmul s3_point_add s3_digest s3_hmac s3_hkdf s3_pbkdf2 s3_aes s3_cmac s3_gcm s3_des3 s3_x25519_public s3_x25519 s3_rsa_raw s3_ed25519_verify s3_rsa_generate s3_rsa_import s3_rsa_signature s3_rsa_check s3_rsa_decipher s3_rsa_encipher s3_rsa_encode_sha256 s3_ds_sign s3_ds_sign_sha256 s3_sha512_t s3_efuse_hmac'.split()
FLAGS=['-Os','-g','-mlongcalls','-ffunction-sections','-fdata-sections','-mtext-section-literals','-fstrict-volatile-bitfields','-fno-jump-tables','-fno-tree-switch-conversion','-Wno-misleading-indentation','-Wall','-Wno-unused-function','-Werror=implicit-function-declaration','-std=gnu17','-fstack-protector-strong','-DESP_PLATFORM','-DMBEDTLS_ALLOW_PRIVATE_ACCESS=','-DMBEDTLS_CONFIG_FILE="crypto_config.h"','-DSOC_MMU_PAGE_SIZE=65536','-DSOC_XTAL_FREQ_MHZ=40','-DS3KEY_SHA512_EXTERNAL','-DBR_LE_UNALIGNED=0','-DBR_BE_UNALIGNED=0','-include','source/crypto_compat.h']
HARDWARE_INCLUDES=('source/include',)
BOOT_SOURCES=tuple('source/bootloader/'+name for name in (
    'partitions.c selection.c esp_bootloader_desc.c uart_periph.c mpu_hal.c efuse_hal_common.c efuse_hal.c mmu_hal.c cache_hal.c bootloader_common_loader.c bootloader_clock_init.c bootloader_mem.c '
    'bootloader_random.c bootloader_random_esp32s3.c bootloader_flash.c bootloader_flash_config_esp32s3.c bootloader_utility.c '
    'flash_partitions.c esp_image_format.c bootloader_sha.c bootloader_init.c bootloader_console.c bootloader_soc.c '
    'bootloader_esp32s3.c bootloader_panic.c flash_encrypt.c flash_encryption_secure_features.c secure_boot_signatures_bootloader.c secure_boot.c '
    'secure_boot_secure_features.c esp_efuse_table.c esp_efuse_fields.c esp_efuse_utility.c esp_efuse_api.c esp_efuse_utility_common.c '
    'esp_efuse_api_key.c cpu_region_protect.c rtc_clk.c rtc_clk_init.c voltage_defaults.c esp_rom_sys.c bootloader_start.c guard.c '
).split())
BOOT_FLAGS=['-DBOOTLOADER_BUILD=1', '-DESP_PLATFORM', '-DNON_OS_BUILD=1', '-DSOC_MMU_PAGE_SIZE=CONFIG_MMU_PAGE_SIZE', '-DSOC_XTAL_FREQ_MHZ=CONFIG_XTAL_FREQ', '-D_GNU_SOURCE', '-mlongcalls', '-fno-builtin-memcpy', '-fno-builtin-memset', '-fno-builtin-bzero', '-ffunction-sections', '-fdata-sections', '-Wall', '-Werror=all', '-Wno-error=unused-function', '-Wno-error=unused-variable', '-Wno-error=unused-but-set-variable', '-Wno-error=deprecated-declarations', '-Wextra', '-Wno-error=extra', '-Wno-unused-parameter', '-Wno-sign-compare', '-Wno-enum-conversion', '-gdwarf-4', '-ggdb', '-Os', '-freorder-blocks', '-fstrict-volatile-bitfields', '-fno-jump-tables', '-fno-tree-switch-conversion', '-fno-stack-protector', '-std=gnu17', '-Wno-old-style-declaration']
def sources():
    items=[p.relative_to(ROOT).as_posix() for p in sorted((ROOT/'source').glob('*.c'))]+['source/startup.S']
    items+=['third_party/mbedtls3/library/'+n+'.c' for n in CRYPTO]+['third_party/monocypher/'+n+'.c' for n in ('monocypher','monocypher-ed25519')]+['third_party/bearssl/'+n+'.c' for n in ('aes_ct','aes_ct_enc','aes_ct_dec','aes_ct_cbcenc','aes_ct_cbcdec')]+['third_party/tinycrypt/source/'+n+'.c' for n in ('hmac','hmac_prng','utils')]
    return items
def compile_units(compiler,units,folder):
    folder.mkdir(parents=True,exist_ok=True)
    def one(unit):
        source,flags,includes=unit;target=folder/source;target=target.with_suffix(target.suffix+'.obj');target.parent.mkdir(parents=True,exist_ok=True);dep=target.with_suffix('.d');stamp=target.with_suffix('.sha256');command=[str(compiler),*flags,*['-I'+str(ROOT/p) for p in includes],'-MMD','-MF',str(dep),'-c',str(ROOT/source),'-o',str(target)]
        def fingerprint():
            inputs=[ROOT/source]
            if dep.exists():inputs+=[Path(p) if Path(p).is_absolute() else ROOT/p for p in shlex.split(dep.read_text().replace('\\\n',' '))[1:]]
            digest=hashlib.sha256(repr(command).encode())
            for path in inputs:digest.update(str(path).encode());digest.update(path.read_bytes() if path.is_file() else b'missing')
            return digest.hexdigest()
        key=fingerprint()
        if not target.exists() or not stamp.exists() or stamp.read_text()!=key:
            subprocess.run(command,cwd=ROOT,check=True);stamp.write_text(fingerprint())
        return str(target),{'directory':str(ROOT),'file':str(ROOT/source),'arguments':command}
    with ThreadPoolExecutor(max_workers=4) as pool:result=list(pool.map(one,units))
    (folder/'compile_commands.json').write_text(json.dumps([x[1] for x in result],indent=2)+'\n');return [x[0] for x in result]
def link(compiler,objects,scripts,output,undefined=(),archives=False):
    flags=['-nostartfiles','-mlongcalls','-Wl,--gc-sections','-Wl,--no-undefined','-Wl,--no-warn-rwx-segments','-Wl,-Map='+str(output.with_suffix('.map'))]+['-Wl,-T,'+str(ROOT/p) for p in scripts]+['-Wl,--undefined='+n for n in undefined]
    subprocess.run([str(compiler),*flags,'-Wl,--start-group',*objects,'-Wl,--end-group',*(['-lgcc'] if archives else ['-lc','-lm','-lgcc']),'-o',str(output)],cwd=ROOT,check=True)
def build(compiler,generated):
    from hardware import verify_efuse_table
    verify_efuse_table()
    folder=BUILD/'firmware';folder.mkdir(parents=True,exist_ok=True)
    from board_config import header
    configuration=header();includes=[str(configuration),'source',generated.as_posix(),'third_party/mbedtls3/include','third_party/mbedtls3/library','third_party/monocypher','third_party/tinycrypt/include','third_party/bearssl','third_party/bearssl/inc',*HARDWARE_INCLUDES]
    units=[]
    for source in sources():
        extra=['-Dmbedtls_mpi_exp_mod=s3_mpi_exp_sw','-Dmbedtls_mpi_mul_mpi=s3_mpi_mul_sw'] if source=='third_party/mbedtls3/library/bignum.c' else []
        if Path(source).stem in ('usb','usb_device','usb_hid','usb_dwc2','usb_dwc2_common'):extra+=['-fno-strict-aliasing']
        units.append((source,FLAGS+extra,includes))
    objects=compile_units(compiler,units,folder/'objects');link(compiler,objects,['source/linker.ld','source/rom.ld'],folder/'s3key.elf',API)
    description={'c_compiler':str(compiler),'build_components':['source','mbedtls','monocypher','bearssl','tinycrypt']};(folder/'project_description.json').write_text(json.dumps(description,indent=2)+'\n');build_bootloader(compiler)
def build_bootloader(compiler):
    folder=BUILD/'firmware/bootloader';includes=['source/bootloader','source/bootloader/include','source',*HARDWARE_INCLUDES]
    objects=compile_units(compiler,[(source,BOOT_FLAGS,includes) for source in BOOT_SOURCES],folder/'objects')
    scripts=['source/rom.ld','source/bootloader.ld']
    link(compiler,objects,scripts,folder/'bootloader.elf',('bootloader_after_init','call_start_cpu0','esp_bootloader_desc','__assert_func'),True);(folder/'project_description.json').write_text(json.dumps({'c_compiler':str(compiler)},indent=2)+'\n')
def images(compiler):
    from toolchain import python_environment
    python=python_environment()/'bin/python';folder=BUILD/'firmware'
    for name in ('s3key','bootloader/bootloader'):
        subprocess.run([str(python),'-m','esptool','--chip','esp32s3','elf2image','--flash_mode','dio','--flash_freq','80m','--flash_size','4MB',*(['--pad-to-size','4KB'] if '/' in name else ['--secure-pad-v2','--elf-sha256-offset','0xb0']),'-o',str(folder/(name+'.bin')),str(folder/(name+'.elf'))],check=True)
    from partition import generate
    path=folder/'partition_table';path.mkdir(exist_ok=True);(path/'partition-table.bin').write_bytes(generate());(folder/'ota_data_initial.bin').write_bytes(b'\xff'*8192)
