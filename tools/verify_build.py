#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
import sys;sys.dont_write_bytecode=True
import argparse,json,re,subprocess
from pathlib import Path

def verify_cache_calls(compiler,elf):
    objdump=compiler.with_name(compiler.name.removesuffix('gcc')+'objdump');output=subprocess.check_output([str(objdump),'-d','-j','.flash.text',str(elf)],text=True)
    if re.search(r'<s3_bus_(?:enter|leave)(?:[+.$][^>]*)?>',output):raise RuntimeError('Flash code references a cache transition directly')

def verify_diagnostic_code(compiler,elf):
    objdump=compiler.with_name(compiler.name.removesuffix('gcc')+'objdump');output=subprocess.check_output([str(objdump),'-d','-j','.iram.text',str(elf)],text=True);function='';found=False
    for line in output.splitlines():
        label=re.match(r'^[0-9a-f]+ <([^>]+)>:',line)
        if label:function=label[1].split('$',1)[0].split('.',1)[0];found=found or function=='boot_uart_report'
        if function=='boot_uart_report' and re.search(r'\b(?:3[c-d]|4[2-3])[0-9a-f]{6}\b',line):raise RuntimeError('Flash reference in IRAM UART reporter: '+line.strip())
    if not found:raise RuntimeError('Missing IRAM UART reporter')

def verify_release(data):
    from config import ROOT
    header=(ROOT/'source/release.h').read_text();version=re.search(r'^#define VERSION "([0-9]+\.[0-9]+\.[0-9]+)"$',header,re.M);numeric=re.search(r'^#define FIRMWARE_VERSION (0x[0-9a-fA-F]+)$',header,re.M)
    if not version or not numeric:raise RuntimeError('Invalid release definitions')
    parts=list(map(int,version[1].split('.')));cmake=re.search(r'project\(s3key VERSION ([0-9.]+)(?: LANGUAGES NONE)?\)',(ROOT/'CMakeLists.txt').read_text())
    if any(part>255 for part in parts) or int(numeric[1],16)!=(parts[0]<<16|parts[1]<<8|parts[2]) or not cmake or cmake[1]!=version[1]:raise RuntimeError('Release macros and CMake version differ')
    if data[48:80].split(b'\0',1)[0]!=version[1].encode() or b'\0' not in data[48:80]:raise RuntimeError('Application descriptor and source release differ')
def verify(folder,signing_keys=None):
    from layout import verify_source,verify_binary
    verify_source();verify_binary((folder/'partition_table/partition-table.bin').read_bytes())
    from target import sources,API
    commands=json.loads((folder/'objects/compile_commands.json').read_text())
    from config import ROOT
    expected={str(ROOT/p) for p in sources()}
    if {row['file'] for row in commands}!=expected:raise RuntimeError('Target source manifest differs from compiler inputs')
    for row in commands:
        if Path(row['file']).stem in ('usb','usb_device','usb_hid','usb_dwc2','usb_dwc2_common') and '-fno-strict-aliasing' not in row['arguments']:raise RuntimeError('USB code requires -fno-strict-aliasing')
        for flag in row['arguments']:
            if flag.startswith('-I') and not Path(flag[2:]).resolve().is_relative_to(ROOT) and not Path(flag[2:]).resolve().is_relative_to(folder):raise RuntimeError('External target include path: '+flag)
    forbidden=('freertos','pthread','esp_wifi','lwip','esp_http','mqtt')
    if any(any(name in row['file'].lower() for name in forbidden) for row in commands):raise RuntimeError('Unexpected framework source in target')
    desc=json.loads((folder/'project_description.json').read_text());components=desc.get('build_components',[])
    if any(n in components for n in ('freertos','pthread','esp_wifi','bt','esp_http_server','esp_https_ota','mqtt','lwip')):raise RuntimeError('Unexpected radio/network component')
    compiler=Path(desc['c_compiler']);nm=compiler.with_name(compiler.name.removesuffix('gcc')+'nm');symbols={line.split()[-1] for line in subprocess.check_output([str(nm),str(folder/'s3key.elf')],text=True).splitlines() if line.split()}
    missing=set((*API,'crypto_extended_selftest','power_init','power_poll','power_health','transport_wait','touch_begin','touch_end','s3_clock_init','s3_watchdog_init','s3_memory_protect','s3_external_memory_protect','s3_control_protect','s3_accelerator_wait','s3_accelerator_progress','card_ds_private','card_key_import_ds','platform_blob_buffer','s3_window_spill'))-symbols
    if missing:raise RuntimeError('Local crypto API missing from target ELF: '+', '.join(sorted(missing)))
    if any(name.split('$',1)[0].split('.',1)[0] in ('s3_read','s3_write','s3_change') for name in symbols):raise RuntimeError('Target MMIO helpers must be inlined')
    verify_cache_calls(compiler,folder/'s3key.elf')
    verify_diagnostic_code(compiler,folder/'s3key.elf')
    if any(name.startswith(('vTask','xTask','xQueue','esp_pm_')) for name in symbols):raise RuntimeError('Unexpected SDK runtime symbols')
    boot_desc=json.loads((folder/'bootloader/project_description.json').read_text());boot_nm=Path(boot_desc['c_compiler']).with_name(Path(boot_desc['c_compiler']).name.removesuffix('gcc')+'nm');boot_symbols=subprocess.check_output([str(boot_nm),str(folder/'bootloader/bootloader.elf')],text=True)
    if ' T bootloader_after_init' not in boot_symbols:raise RuntimeError('Missing pre-provisioning bootloader guard')
    size=(folder/'s3key.bin').stat().st_size
    from layout import MACROS
    if size>MACROS['APP_SIZE']:raise RuntimeError('Application does not fit OTA slot')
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
