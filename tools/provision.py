#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
import sys;sys.dont_write_bytecode=True
import argparse,json,os,subprocess,re,tempfile
from pathlib import Path
from config import WORKSPACE,workspace_init
from toolchain import host_tool
PLAN={'target':'esp32s3','flash_bytes':4194304,'key_blocks':{'BLOCK_KEY0':'HMAC_UP storage root','BLOCK_KEY1':'HMAC_DOWN_DIGITAL_SIGNATURE root','BLOCK_KEY2':'XTS_AES_256_KEY_1; first 32 bytes of backed-up per-device flash key','BLOCK_KEY3':'XTS_AES_256_KEY_2; last 32 bytes of backed-up per-device flash key','BLOCK_KEY4..5':'two Secure Boot digests, current and standby; no spare key block'},'security':{'secure_boot':'RSA-PSS-3072','flash_encryption':'XTS-AES-256 release; host-generated 64-byte per-device key','debug':'USB JTAG and pad JTAG disabled','rom_download':'secure UART retained; USB Serial/JTAG and USB OTG ROM download disabled','updates':'owner-authorized application over USB HID; signed/pre-encrypted bootloader over UART'},'irreversible':['HMAC key programming/read protection','Secure Boot digest and enable','Flash Encryption keys and release mode','debug disable','USB ROM download disable']}
def device_folder(device_id):
    if not device_id or not re.fullmatch(r'[A-Za-z0-9_-]{1,64}',device_id):raise ValueError('A unique --device-id is required for per-device secrets')
    folder=WORKSPACE/'keys/devices'/device_id;folder.mkdir(parents=True,exist_ok=True);os.chmod(WORKSPACE/'keys',0o700);os.chmod(folder.parent,0o700);os.chmod(folder,0o700);return folder
def secret(path,length,create=False):
    if path.is_symlink():raise ValueError('Secret must not be a symlink: '+str(path))
    if create and not path.exists():
        fd=os.open(path,os.O_WRONLY|os.O_CREAT|os.O_EXCL,0o600)
        with os.fdopen(fd,'wb') as f:f.write(os.urandom(length))
    value=path.read_bytes()
    if len(value)!=length:raise ValueError('Wrong key length: '+str(path))
    if path.stat().st_mode&0o077:raise ValueError('Private key requires mode 0600: '+str(path))
    return value
def flash_key_args(folder,temporary):
    value=secret(folder/'flash-xts.bin',64);args=[]
    if value[:32]==value[32:]:raise ValueError('XTS key halves must be distinct')
    for i in range(2):
        path=Path(temporary)/('xts-'+str(i)+'.bin');fd=os.open(path,os.O_WRONLY|os.O_CREAT|os.O_EXCL,0o600)
        with os.fdopen(fd,'wb') as f:f.write(value[32*i:32*(i+1)])
        args+=['BLOCK_KEY'+str(2+i),str(path),'XTS_AES_256_KEY_'+str(1+i)]
    return args
def main():
    p=argparse.ArgumentParser();p.add_argument('command',choices=['plan','prepare','summary','storage-root','ds-root','flash-key']);p.add_argument('--port');p.add_argument('--device-id');p.add_argument('--confirm-irreversible',choices=['ESP32-S3']);a=p.parse_args();workspace_init()
    if a.command=='plan':print(json.dumps(PLAN,indent=2));return
    if a.command=='prepare':
        folder=device_folder(a.device_id)
        for name,length in [('storage-hmac.bin',32),('ds-hmac.bin',32),('flash-xts.bin',64)]:secret(folder/name,length,True)
        print('Per-device secrets:',folder);print('Back up this directory and the signing keys offline before any eFuse programming.');return
    if not a.port:raise SystemExit('--port is required')
    tool=host_tool('espefuse.py')
    if a.command=='summary':subprocess.run([tool,'--chip','esp32s3','--port',a.port,'summary'],check=True);return
    if not a.confirm_irreversible:raise SystemExit('This permanently programs an eFuse key. Inspect summary first; requires --confirm-irreversible ESP32-S3')
    folder=device_folder(a.device_id)
    if a.command=='flash-key':
        with tempfile.TemporaryDirectory(prefix='provision-',dir=WORKSPACE/'env/tmp') as temporary:subprocess.run([tool,'--chip','esp32s3','--port',a.port,'burn_key',*flash_key_args(folder,temporary)],check=True)
        return
    ds=a.command=='ds-root';key=folder/('ds-hmac.bin' if ds else 'storage-hmac.bin')
    secret(key,32)
    subprocess.run([str(tool),'--chip','esp32s3','--port',a.port,'burn_key','BLOCK_KEY1' if ds else 'BLOCK_KEY0',str(key),'HMAC_DOWN_DIGITAL_SIGNATURE' if ds else 'HMAC_UP'],check=True)
if __name__=='__main__':main()
