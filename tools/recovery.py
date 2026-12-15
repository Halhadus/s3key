#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
import sys;sys.dont_write_bytecode=True
import argparse,hashlib,os,re,shlex,subprocess,tempfile
from pathlib import Path
from config import ROOT,BUILD,WORKSPACE,workspace_init
from provision import device_folder,secret
from toolchain import host_tool
from signing import verify_rsa_signature,load_key
from layout import MACROS

def validate_bootloader(data):
    if not 8192<=len(data)<=0xf000 or len(data)%4096:raise ValueError('Signed bootloader must fit below partition table at 0xf000')
    if data[0]!=0xe9 or not 1<=data[1]<=16 or int.from_bytes(data[12:14],'little')!=9:raise ValueError('Expected an ESP32-S3 bootloader image')
    if data[2]!=2 or data[3]>>4!=2:raise ValueError('Expected DIO / 4 MiB Flash image')
    if int.from_bytes(data[32:36],'little')!=0x50:raise ValueError('Expected ESP32-S3 bootloader descriptor')
def validate_application(data):
    if not 8192<=len(data)<=MACROS['APP_SIZE'] or len(data)%4096:raise ValueError('Signed application must fit an OTA slot and include its signature sector')
    if data[0]!=0xe9 or not 1<=data[1]<=16 or data[2]!=2 or data[3]>>4!=2 or int.from_bytes(data[12:14],'little')!=9:raise ValueError('Expected ESP32-S3 DIO / 4 MiB application image')
    if data[32:36]!=bytes.fromhex('3254cdab') or data[36:40]!=bytes(4) or data[80:112].split(b'\0',1)[0]!=b's3key' or b'\0' not in data[80:112]:raise ValueError('Expected s3key application with zero security version')
    version=data[48:80].split(b'\0',1)[0]
    if b'\0' not in data[48:80] or not re.fullmatch(rb'[0-9]{1,3}\.[0-9]{1,3}\.[0-9]{1,3}',version) or any(int(part)>255 for part in version.split(b'.')):raise ValueError('Invalid application version')
def security_config(path):
    values=dict(re.findall(r'^#define (CONFIG_\w+) (\S+)$',path.read_text(),re.M))
    for name in ('SECURE_BOOT_V2_ENABLED','SECURE_FLASH_ENC_ENABLED','SECURE_FLASH_ENCRYPTION_AES256','SECURE_FLASH_ENCRYPTION_MODE_RELEASE','SECURE_ENABLE_SECURE_ROM_DL_MODE'):
        if values.get('CONFIG_'+name)!='1':raise ValueError('Required security policy missing: '+name)
    if values.get('CONFIG_BOOTLOADER_APP_ANTI_ROLLBACK')=='1' or values.get('CONFIG_SECURE_DISABLE_ROM_DL_MODE')=='1' or values.get('CONFIG_PARTITION_TABLE_OFFSET')!='0xf000':raise ValueError('Incompatible UART recovery or partition-table configuration')
def uart_commands(tool,port,image):
    base=[tool,'--chip','esp32s3','--port',port,'--baud','115200','--before','no_reset','--after','no_reset','--no-stub']
    writes=image if isinstance(image,list) else [[(0,image)]]
    return [base+['get_security_info']]+[base+['write_flash','--force','--no-compress','--flash_mode','keep','--flash_freq','keep','--flash_size',f"{MACROS['FLASH_BYTES']//0x100000}MB",*[arg for address,path in group for arg in (hex(address),str(path))]] for group in writes]
def encrypt_copy(data,xts,address,key=None):
    tool=host_tool('espsecure.py')
    with tempfile.TemporaryDirectory(prefix='recovery-',dir=WORKSPACE/'env/tmp') as temporary:
        source=Path(temporary)/'input.bin';source.write_bytes(data);cipher=Path(temporary)/'cipher.bin';plain=Path(temporary)/'roundtrip.bin'
        if key:
            from cryptography.hazmat.primitives import serialization
            public=Path(temporary)/'public.pem';public.write_bytes(key.public_bytes(serialization.Encoding.PEM,serialization.PublicFormat.SubjectPublicKeyInfo));subprocess.run([tool,'verify_signature','--version','2','--keyfile',str(public),str(source)],check=True)
        subprocess.run([tool,'encrypt_flash_data','--aes_xts','--keyfile',str(xts),'--address',hex(address),'--output',str(cipher),str(source)],check=True)
        subprocess.run([tool,'decrypt_flash_data','--aes_xts','--keyfile',str(xts),'--address',hex(address),'--output',str(plain),str(cipher)],check=True)
        if plain.read_bytes()!=data:raise ValueError('Flash-encryption round-trip failed')
        return cipher.read_bytes()
def load_authority(path):
    from cryptography.hazmat.primitives import serialization
    from cryptography.hazmat.primitives.asymmetric import rsa
    if path.read_bytes().startswith(b'-----BEGIN PUBLIC KEY-----'):
        key=serialization.load_pem_public_key(path.read_bytes())
        if not isinstance(key,rsa.RSAPublicKey) or key.key_size!=3072:raise ValueError('Secure Boot authority must be RSA-3072')
        return key
    return load_key(path).public_key()
def prepare(device_id,image,key,output=None,*,address=0,authority=None):
    workspace_init();security_config(ROOT/'source/bootloader/target_config.h');data=image.read_bytes()
    if address==0:validate_bootloader(data)
    elif address in (MACROS['APP_BASE'],MACROS['APP_SECOND_BASE']):validate_application(data)
    else:raise ValueError('Unsupported recovery image address')
    folder=device_folder(device_id);secret(folder/'flash-xts.bin',64)
    signing=authority if authority is not None else load_authority(key)
    print('Expected Secure Boot key digest:',verify_rsa_signature(data,signing))
    digest=hashlib.sha256(data).hexdigest()
    output=(output or WORKSPACE/'packages'/device_id/(('bootloader' if not address else 'application-'+hex(address))+'-'+digest[:12]+'.xts.bin')).resolve()
    if not output.is_relative_to((WORKSPACE/'packages').resolve()):raise ValueError('Recovery output must be under workspace/packages')
    encrypted=encrypt_copy(data,folder/'flash-xts.bin',address,signing)
    if len(encrypted)!=len(data):raise ValueError('Unexpected encrypted image size')
    output.parent.mkdir(parents=True,exist_ok=True)
    if output.exists():
        if output.read_bytes()!=encrypted:raise ValueError('Refusing to replace different recovery ciphertext: '+str(output))
    else:
        fd=os.open(output,os.O_WRONLY|os.O_CREAT|os.O_EXCL,0o600)
        with os.fdopen(fd,'wb') as f:f.write(encrypted)
    return output,digest,hashlib.sha256(encrypted).hexdigest()
def prepare_application(device_id,image,key,*,authority=None):
    applications=[(address,prepare(device_id,image,key,address=address,authority=authority)[0]) for address in (MACROS['APP_BASE'],MACROS['APP_SECOND_BASE'])]
    xts=device_folder(device_id)/'flash-xts.bin';data=encrypt_copy(b'\xff'*0x2000,xts,MACROS['OTA_DATA_BASE']);name=hashlib.sha256(data).hexdigest()[:12];output=WORKSPACE/'packages'/device_id/('otadata-'+name+'.xts.bin')
    if output.exists():
        if output.read_bytes()!=data:raise ValueError('Existing OTA recovery ciphertext differs')
    else:
        fd=os.open(output,os.O_WRONLY|os.O_CREAT|os.O_EXCL,0o600)
        with os.fdopen(fd,'wb') as stream:stream.write(data)
    return [applications,[(MACROS['OTA_DATA_BASE'],output)]]
def prepare_initialization(device_id):
    from layout import verify_binary
    table=(BUILD/'firmware/partition_table/partition-table.bin').read_bytes();verify_binary(table);folder=device_folder(device_id);xts=folder/'flash-xts.bin';secret(xts,64);writes=[]
    for name,address,data in [('credentials',MACROS['STORE_BASE'],b'\xff'*(MACROS['STORE_END']-MACROS['STORE_BASE'])),('vault',MACROS['VAULT_BASE'],b'\xff'*MACROS['VAULT_SIZE']),('objects',MACROS['OBJECT_BASE'],b'\xff'*MACROS['OBJECT_SIZE']),('partition-table',MACROS['PARTITION_TABLE_BASE'],table)]:
        encrypted=encrypt_copy(data,xts,address);output=WORKSPACE/'packages'/device_id/(name+'-'+hashlib.sha256(encrypted).hexdigest()[:12]+'.xts.bin');output.parent.mkdir(parents=True,exist_ok=True)
        if output.exists():
            if output.read_bytes()!=encrypted:raise ValueError('Existing initialization ciphertext differs: '+str(output))
        else:
            fd=os.open(output,os.O_WRONLY|os.O_CREAT|os.O_EXCL,0o600)
            with os.fdopen(fd,'wb') as stream:stream.write(encrypted)
        writes.append((address,output))
    return [writes[:-1],writes[-1:]]

def uart_security(port):
    from esptool.targets.esp32s3 import ESP32S3ROM
    from esptool.cmds import get_security_info
    with ESP32S3ROM(port,115200) as chip:
        chip.connect(mode='no_reset');info=chip.get_security_info();get_security_info(chip,None);return info

def validate_uart_security(info):
    flags=info.get('flags',0);purposes=tuple(info.get('key_purposes',()));required=(1<<0)|(1<<2)|(1<<7)|(1<<9)|(1<<10)
    if info.get('chip_id')!=9 or flags&required!=required or info.get('flash_crypt_cnt')!=7 or purposes[:6]!=(8,7,2,3,9,10):raise ValueError('Connected device does not match the secured ESP32-S3 recovery policy')
    if flags&0x18==0x18:raise ValueError('Both configured Secure Boot signing authorities are revoked')

def write_uart(tool,port,images):
    validate_uart_security(uart_security(port))
    for command in uart_commands(tool,port,images)[1:]:
        print(shlex.join(command),flush=True);subprocess.run(command,check=True)

def main():
    p=argparse.ArgumentParser(description='Prepare or write signed, pre-encrypted UART recovery images.');p.add_argument('--application',action='store_true');p.add_argument('--initialize',action='store_true',help='write the partition table and clear credential/application-object storage');p.add_argument('--bootloader',action='store_true');p.add_argument('--write',action='store_true');p.add_argument('--device-id',required=True);p.add_argument('--port',required=True);p.add_argument('--image',type=Path);p.add_argument('--key',type=Path,default=WORKSPACE/'keys/secure-boot.pem');p.add_argument('--output',type=Path);a=p.parse_args()
    if a.initialize and (not a.application or not a.bootloader):p.error('--initialize requires --bootloader and --application')
    if a.application and a.output:p.error('--output is only available for bootloader recovery')
    if a.application and a.bootloader and a.image:p.error('--image requires selecting only one image type')
    boot=a.bootloader or not a.application;authority=load_authority(a.key);images=[]
    if boot:images.append([(0,prepare(a.device_id,a.image or BUILD/'firmware/bootloader/bootloader.bin',a.key,a.output,authority=authority)[0])])
    if a.application:
        app=prepare_application(a.device_id,a.image or BUILD/'firmware/s3key.bin',a.key,authority=authority);images+=app[:-1]+(prepare_initialization(a.device_id) if a.initialize else [])+app[-1:]
    print('Device:',a.device_id)
    for group in images:
        for address,image in group:print('Prepared:',hex(address),image)
    tool=host_tool('esptool.py')
    if a.write:write_uart(tool,a.port,images)
    else:
        for command in uart_commands(tool,a.port,images):print(shlex.join(command))
if __name__=='__main__':
    try:main()
    except (ValueError,OSError,RuntimeError) as error:raise SystemExit(str(error))
    except subprocess.CalledProcessError as error:raise SystemExit(error.returncode)
