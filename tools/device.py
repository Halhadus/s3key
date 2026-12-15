#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
import sys;sys.dont_write_bytecode=True
import argparse,struct,os,getpass,json,hashlib
from pathlib import Path
from fido2.hid import CtapHidDevice,list_descriptors,open_connection
from config import USB_VID,USB_PID

def connect(path=None):
    devices=[d for d in list_descriptors() if d.vid==USB_VID and d.pid==USB_PID and (path is None or os.fsdecode(d.path)==path)]
    if not devices:raise RuntimeError(f'No accessible S3Key FIDO HID device found ({USB_VID:04x}:{USB_PID:04x}); check hidraw permissions and USB interfaces')
    if len(devices)!=1:raise RuntimeError('Multiple S3Key devices found; select one with --path /dev/hidrawN')
    connection=open_connection(devices[0])
    try:return CtapHidDevice(devices[0],connection)
    except BaseException:connection.close();raise
def vendor(device,request):
    result=device.call(0x40,request)
    if not result or result[0]:raise RuntimeError('Device rejected request: '+result.hex())
    return result[1:]
def main(argv=None,ask=None,emit=print):
    ask=ask or getpass.getpass
    p=argparse.ArgumentParser();p.add_argument('--path');sub=p.add_subparsers(dest='command',required=True);sub.add_parser('health');sub.add_parser('info');sub.add_parser('reset');sub.add_parser('set-pin');sub.add_parser('change-pin');sub.add_parser('credentials');delete=sub.add_parser('delete');delete.add_argument('credential_id');uv=sub.add_parser('always-uv');uv.add_argument('value',choices=['on','off']);minimum=sub.add_parser('minimum-pin');minimum.add_argument('length',type=int);up=sub.add_parser('update');up.add_argument('bundle',type=Path);a=p.parse_args(argv);device=connect(a.path)
    try:
        if a.command=='health':
            data=vendor(device,b'\0')
            if len(data)!=100 or struct.unpack_from('<I',data)[0]!=0x334b5953:raise ValueError('Invalid health response')
            names=['magic','firmware','boot_status','crypto_fault','storage_ok','secure_boot','flash_encryption','usb_jtag_disabled','pad_jtag_disabled','psram_bytes','free_internal_bytes','resident_slots','resident_used','storage_free_bytes','usb_rom_download_disabled','temperature_c','peak_temperature_c','temperature_valid','thermal_throttled','cpu_min_mhz','cpu_max_mhz','usb_suspended','power_ok','cpu_current_mhz'];values=dict(zip(names,struct.unpack('<15I2i7I',data[:96])))
            for name in ('temperature_c','peak_temperature_c'):values[name]=None if values[name]==-2147483648 else values[name]/1000
            for name in ('cpu_min_mhz','cpu_max_mhz','cpu_current_mhz'):
                if values[name]==0xffffffff:values[name]=None
            states=struct.unpack_from('<I',data,96)[0];values['credential_exportable']=bool(states&0x10000);names=('openpgp_user_pin','openpgp_admin_pin','piv_pin','piv_puk','piv_management_key','oath_password','vault_password');values['application_security']={name:('unknown','factory_default' if i<5 else 'not_set','changed' if i<5 else 'set','unknown')[(states>>(2*i))&3] for i,name in enumerate(names)}
            emit(values)
        elif a.command=='update':
            data=a.bundle.read_bytes()
            if len(data)<112 or data[:4]!=b'S3U1' or data[12:16]!=bytes(4) or struct.unpack_from('<I',data,4)[0]!=len(data)-112 or hashlib.sha256(data[112:]).digest()!=data[16:48]:raise ValueError('Invalid bundle')
            vendor(device,b'\x01'+data[:112]);image=data[112:]
            for at in range(0,len(image),1920):vendor(device,b'\x02'+struct.pack('<I',at)+image[at:at+1920])
            vendor(device,b'\x03');vendor(device,b'\x04')
        else:
            from fido2.ctap2 import Ctap2,ClientPin,Config,CredentialManagement
            ctap=Ctap2(device)
            if a.command=='info':emit(ctap.get_info())
            elif a.command=='reset':ctap.reset();emit('Authenticator reset')
            elif a.command in ('set-pin','change-pin'):
                pin=ClientPin(ctap);old=ask('Current PIN: ') if a.command=='change-pin' else None;new=ask('New PIN: ')
                if new!=ask('Repeat new PIN: '):raise ValueError('PINs do not match')
                if old is None:pin.set_pin(new)
                else:pin.change_pin(old,new)
                emit('PIN updated')
            else:
                pin=ClientPin(ctap);permission=ClientPin.PERMISSION.CREDENTIAL_MGMT if a.command in ('credentials','delete') else ClientPin.PERMISSION.AUTHENTICATOR_CFG;token=pin.get_pin_token(ask('PIN: '),permission)
                if a.command in ('credentials','delete'):
                    manager=CredentialManagement(ctap,pin.protocol,token)
                    if a.command=='delete':manager.delete_cred({'type':'public-key','id':bytes.fromhex(a.credential_id)})
                    else:
                        rows=[]
                        if manager.get_metadata()[1]:
                            for rp in manager.enumerate_rps():rows.append({'rp':rp[3],'credentials':manager.enumerate_creds(rp[4])})
                        emit(json.dumps(rows,indent=2,default=lambda value:value.hex() if isinstance(value,bytes) else str(value)))
                else:
                    config=Config(ctap,pin.protocol,token)
                    if a.command=='minimum-pin':config.set_min_pin_length(a.length)
                    elif bool(ctap.get_info().options.get('alwaysUv'))!=(a.value=='on'):config.toggle_always_uv()
    finally:device.close()
if __name__=='__main__':main()
