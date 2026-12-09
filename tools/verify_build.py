#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
import sys;sys.dont_write_bytecode=True
import argparse,json,re,subprocess
from pathlib import Path

def verify_release(data):
    from config import ROOT
    header=(ROOT/'firmware/release.h').read_text();version=re.search(r'^#define VERSION "([0-9]+\.[0-9]+\.[0-9]+)"$',header,re.M);numeric=re.search(r'^#define FIRMWARE_VERSION (0x[0-9a-fA-F]+)$',header,re.M)
    if not version or not numeric:raise RuntimeError('Invalid release definitions')
    parts=list(map(int,version[1].split('.')));cmake=re.search(r'project\(s3key VERSION ([0-9.]+)\)',(ROOT/'CMakeLists.txt').read_text())
    if any(part>255 for part in parts) or int(numeric[1],16)!=(parts[0]<<16|parts[1]<<8|parts[2]) or not cmake or cmake[1]!=version[1]:raise RuntimeError('Release macros and CMake version differ')
    if data[48:80].split(b'\0',1)[0]!=version[1].encode() or b'\0' not in data[48:80]:raise RuntimeError('Application descriptor and source release differ')
def verify(folder,signing_keys=None):
    from layout import verify_source,verify_binary
    verify_source();verify_binary((folder/'partition_table/partition-table.bin').read_bytes())
    config={}
    for line in (folder/'sdkconfig').read_text().splitlines():
        if line.startswith('CONFIG_') and '=' in line:k,v=line.split('=',1);config[k]=v
    required={'MBEDTLS_TLS_DISABLED':'y','MBEDTLS_HKDF_C':'y','MBEDTLS_GCM_C':'y','MBEDTLS_DES_C':'y','MBEDTLS_INTERNAL_MEM_ALLOC':'y',**{('MBEDTLS_ECP_DP_'+n+'_ENABLED'):'y' for n in ('SECP256R1','SECP256K1','SECP384R1','SECP521R1','BP256R1','BP384R1','BP512R1')},'IDF_TARGET':'"esp32s3"','ESPTOOLPY_FLASHSIZE_4MB':'y','SPIRAM':'y','MBEDTLS_HARDWARE_AES':'y','MBEDTLS_HARDWARE_SHA':'y','MBEDTLS_HARDWARE_MPI':'y','MBEDTLS_CCM_C':'y','MBEDTLS_SHA512_C':'y','ESP_SYSTEM_MEMPROT_FEATURE':'y','ESP_SYSTEM_MEMPROT_FEATURE_LOCK':'y','COMPILER_STACK_CHECK_MODE_STRONG':'y','BOOTLOADER_APP_ROLLBACK_ENABLE':'y','SECURE_SIGNED_ON_UPDATE':'y'}
    required.update({'SECURE_BOOT_V2_ENABLED':'y','SECURE_FLASH_ENC_ENABLED':'y','SECURE_FLASH_ENCRYPTION_AES256':'y','SECURE_FLASH_ENCRYPTION_MODE_RELEASE':'y','SECURE_ENABLE_SECURE_ROM_DL_MODE':'y','ESPTOOLPY_FLASHMODE_DIO':'y','PARTITION_TABLE_OFFSET':'0xf000'})
    required.update({'PM_ENABLE':'y','FREERTOS_USE_TICKLESS_IDLE':'y','FREERTOS_HZ':'100'})
    for name,value in required.items():
        if config.get('CONFIG_'+name)!=value:raise RuntimeError('Required build policy missing: '+name+'='+value)
    forbidden=['SECURE_BOOT_BUILD_SIGNED_BINARIES','ESP_WIFI_ENABLED','BT_ENABLED','SECURE_BOOT_ALLOW_JTAG','SECURE_BOOT_ENABLE_AGGRESSIVE_KEY_REVOKE','SECURE_DISABLE_ROM_DL_MODE','BOOTLOADER_APP_ANTI_ROLLBACK','SECURE_BOOT_ALLOW_UNUSED_DIGEST_SLOTS','SECURE_BOOT_V2_ALLOW_EFUSE_RD_DIS','SECURE_BOOT_ALLOW_ROM_BASIC','SECURE_BOOT_SKIP_VALIDATE_IN_DEEP_SLEEP','BOOTLOADER_SKIP_VALIDATE_IN_DEEP_SLEEP','BOOTLOADER_SKIP_VALIDATE_ON_POWER_ON','BOOTLOADER_SKIP_VALIDATE_ALWAYS']
    for name in forbidden:
        if config.get('CONFIG_'+name)=='y':raise RuntimeError('Forbidden configuration: '+name)
    desc=json.loads((folder/'project_description.json').read_text());components=desc.get('build_components',[])
    if any(n in components for n in ('esp_wifi','bt','esp_http_server','esp_https_ota','mqtt','lwip')):raise RuntimeError('Unexpected radio/network component')
    compiler=Path(desc['c_compiler']);nm=compiler.with_name(compiler.name.removesuffix('gcc')+'nm');symbols={line.split()[-1] for line in subprocess.check_output([str(nm),str(folder/'s3key.elf')],text=True).splitlines() if line.split()}
    api=('s3_rsa_generate','s3_rsa_import','s3_rsa_signature','s3_rsa_decipher','s3_ec_generate','s3_ec_sign','s3_ecdh','s3_x25519','s3_aes','s3_cmac','s3_gcm','s3_des3','s3_hkdf','s3_pbkdf2','s3_sha512_t','s3_ds_sign_sha256','crypto_extended_selftest')
    missing=set((*api,'power_init','power_poll','power_health','transport_wait','board_touch_begin','board_touch_end'))-symbols
    if missing:raise RuntimeError('Local crypto API missing from target ELF: '+', '.join(sorted(missing)))
    boot_desc=json.loads((folder/'bootloader/project_description.json').read_text());boot_nm=Path(boot_desc['c_compiler']).with_name(Path(boot_desc['c_compiler']).name.removesuffix('gcc')+'nm');boot_symbols=subprocess.check_output([str(boot_nm),str(folder/'bootloader/bootloader.elf')],text=True)
    if ' T bootloader_after_init' not in boot_symbols:raise RuntimeError('Missing pre-provisioning bootloader guard')
    size=(folder/'s3key.bin').stat().st_size
    if size>0x140000:raise RuntimeError('Application does not fit OTA slot')
    from config import WORKSPACE
    from signing import load_key,verify_rsa_signature
    signing_keys=signing_keys if signing_keys is not None else [load_key(WORKSPACE/'keys'/name) for name in ('secure-boot.pem','secure-boot-standby.pem')]
    for image in (folder/'s3key.bin',folder/'bootloader/bootloader.bin'):
        data=image.read_bytes()
        if image.name=='s3key.bin':verify_release(data)
        if image.name=='s3key.bin' and (data[32:36]!=bytes.fromhex('3254cdab') or data[36:40]!=bytes(4)):raise RuntimeError('Expected ESP application descriptor with zero reserved security version')
        if image.name=='bootloader.bin' and len(data)>0xf000:raise RuntimeError('Signed bootloader overlaps the partition table')
        if sum(data[-4096+1216*i:-4096+1216*i+4]==b'\xe7\x02\0\0' for i in range(3))!=2:raise RuntimeError('Expected exactly two Secure Boot signature blocks')
        for key in signing_keys:verify_rsa_signature(image.read_bytes(),key)
    print('Verified:',size,'bytes; Secure Boot signatures: 2')
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('folder',type=Path);a=p.parse_args();verify(a.folder)
