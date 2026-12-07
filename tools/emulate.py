#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Run signed firmware on Espressif's ESP32-S3 QEMU machine."""
import sys;sys.dont_write_bytecode=True
import argparse,csv,hashlib,json,os,re,shutil,signal,socket,subprocess,tempfile,time
from pathlib import Path
from config import ROOT,WORKSPACE,BUILD,workspace_init
from sdk import IDF_COMMIT,sdk_path,tools_path,environment,sdk_tool
QEMU_VERSION='esp_develop_9.2.2_20260417'
ROM_VERSION='20260528'
GDB_VERSION='17.1_20260402'
RESET_REGISTERS={'SPI1_MISC':{'address':0x60002034,'value':2}}
BOARD={'name':'ESP32-S3-Zero Mini compatible','chip':'ESP32-S3FH4R2','machine':'esp32s3','flash_bytes':0x400000,'psram_bytes':0x200000,'presence_gpio':0,'rgb_gpio':21,'usb_pins':[19,20]}
REGIONS=((0,'bootloader/bootloader.bin'),(0xf000,'partition_table/partition-table.bin'),(0x10000,'ota_data_initial.bin'),(0x20000,'s3key.bin'))
def sha(data):return hashlib.sha256(data).hexdigest()
def private_write(path,data):
    path.parent.mkdir(parents=True,exist_ok=True);path.write_bytes(data);path.chmod(0o600)
def field_table():
    table={}
    with (sdk_path()/'components/efuse/esp32s3/esp_efuse_table.csv').open() as stream:
        for row in csv.reader(stream):
            if len(row)>=4 and row[1].strip()=='EFUSE_BLK0' and row[0].strip():table[row[0].strip()]=(int(row[2]),int(row[3]))
    return table
def field(data,name,value=None):
    bit,size=field_table()[name];word=int.from_bytes(data[:24],'little');mask=(1<<size)-1
    if value is None:return (word>>bit)&mask
    if not 0<=value<=mask:raise ValueError('eFuse field value outside width: '+name)
    word=(word&~(mask<<bit))|(value<<bit);data[:24]=word.to_bytes(24,'little')
def seeded_efuses(roots):
    # QEMU persists compact little-endian read blocks, not espefuse --virt memory.
    data=bytearray(1024)
    for i,purpose in enumerate((8,7,2,3)):
        field(data,'KEY_PURPOSE_'+str(i),purpose);field(data,'WR_DIS.KEY_PURPOSE_'+str(i),1);field(data,'WR_DIS.BLOCK_KEY'+str(i),1);field(data,'RD_DIS.BLOCK_KEY'+str(i),1);key=roots[i];data[112+32*i:144+32*i]=key if i<2 else key[::-1]
    return data
def runtime():
    env=environment();base=tools_path();qemu=base/'tools/qemu-xtensa'/QEMU_VERSION/'qemu/bin/qemu-system-xtensa';gdb=base/'tools/xtensa-esp-elf-gdb'/GDB_VERSION/'xtensa-esp-elf-gdb/bin/xtensa-esp32s3-elf-gdb';rom=base/'tools/qemu-xtensa'/QEMU_VERSION/'qemu/share/qemu/esp32s3_rev0_rom.bin';symbols=base/'tools/esp-rom-elfs'/ROM_VERSION/'esp32s3_rev0_rom.elf'
    for path in (qemu,gdb,rom,symbols):
        if not path.is_file():raise RuntimeError('Missing emulator dependency: '+str(path)+'. Run tools/emulate.py setup with the project interpreter.')
    version=subprocess.check_output([str(qemu),'--version'],env=env,text=True)
    if '('+QEMU_VERSION+')' not in version:raise RuntimeError('Unexpected Espressif QEMU version')
    return {'env':env,'qemu':qemu,'gdb':gdb,'rom':rom,'symbols':symbols}
def setup():
    env=environment();subprocess.run([str(Path(env['IDF_PYTHON_ENV_PATH'])/'bin/python'),str(sdk_path()/'tools/idf_tools.py'),'install','qemu-xtensa','xtensa-esp-elf-gdb','esp-rom-elfs'],env=env,cwd=WORKSPACE/'env',check=True);runtime();print('Emulator dependencies installed.')
def prepare(device='zero-mini'):
    if not re.fullmatch(r'[A-Za-z0-9_-]{1,48}',device):raise ValueError('Invalid virtual device name')
    workspace_init();rt=runtime();build=BUILD/'firmware'
    from verify_build import verify
    verify(build)
    config=dict(line.split('=',1) for line in (build/'sdkconfig').read_text().splitlines() if line.startswith('CONFIG_') and '=' in line)
    for name,value in [('S3KEY_PRESENCE_GPIO','0'),('S3KEY_RGB_GPIO','21')]:
        if config.get('CONFIG_'+name)!=value:raise ValueError('The Zero Mini virtual board requires '+name+'='+value)
    identity=WORKSPACE/'keys/emulation'/device;identity.mkdir(parents=True,exist_ok=True);identity.chmod(0o700);roots=[]
    for name in ('storage-hmac.bin','ds-hmac.bin','xts-1.bin','xts-2.bin'):
        path=identity/name
        if path.is_symlink():raise ValueError('Virtual roots must not be symlinks')
        if not path.exists():private_write(path,os.urandom(32))
        if path.stat().st_mode&0o077 or len(path.read_bytes())!=32:raise ValueError('Invalid virtual root: '+str(path))
        roots.append(path.read_bytes())
    if roots[2]==roots[3]:raise ValueError('Virtual XTS halves must differ')
    images={name:(build/name).read_bytes() for _,name in REGIONS};fingerprint=sha(b''.join(images.values())+(build/'s3key.elf').read_bytes())[:20];folder=WORKSPACE/'state/emulation'/device/fingerprint;folder.mkdir(parents=True,exist_ok=True);folder.chmod(0o700)
    flash=bytearray(b'\xff'*BOARD['flash_bytes'])
    for offset,name in REGIONS:flash[offset:offset+len(images[name])]=images[name]
    for name,data in [('initial-flash.bin',flash),('initial-efuse.bin',seeded_efuses(roots))]:
        path=folder/name
        if path.exists() and path.read_bytes()!=data:raise ValueError('Virtual fixture changed: '+str(path))
        if not path.exists():private_write(path,data)
    metadata={'format':1,'board':BOARD,'qemu':QEMU_VERSION,'qemu_sha256':sha(rt['qemu'].read_bytes()),'sdk_commit':IDF_COMMIT,'virtual_clock':'icount shift=2,sleep=off','register_resets':RESET_REGISTERS,'rom_sha256':sha(rt['rom'].read_bytes()),'rom_symbols_sha256':sha(rt['symbols'].read_bytes()),'images':{name:sha(data) for name,data in images.items()},'build':str(build),'identity':str(identity)}
    private_write(folder/'device.json',(json.dumps(metadata,indent=2)+'\n').encode());return folder,rt
class Machine:
    def __init__(self,folder,rt,download=False):self.folder=Path(folder);self.rt=rt;self.download=download;self.process=None
    def __enter__(self):
        listen=socket.socket();listen.bind(('127.0.0.1',0));self.port=listen.getsockname()[1];listen.close();serial='null'
        if self.download:
            uart=socket.socket();uart.bind(('127.0.0.1',0));self.uart_port=uart.getsockname()[1];uart.close();serial=f'tcp:127.0.0.1:{self.uart_port},server=on,wait=off'
        escape=lambda p:str(p).replace(',',',,');args=[str(self.rt['qemu']),'-L',str(self.rt['rom'].parent),'-machine','esp32s3','-m','2M',*([] if self.download else ['-icount','shift=2,sleep=off']),'-display','none','-monitor','none','-serial',serial,'-nic','none','-drive','file='+escape(self.folder/'flash.bin')+',if=mtd,format=raw','-drive','file='+escape(self.folder/'efuse.bin')+',if=none,format=raw,id=efuse','-global','driver=nvram.esp32s3.efuse,property=drive,value=efuse','-global','driver=esp32s3.gpio,property=strap_mode,value='+('0' if self.download else '4'),'-S','-gdb','tcp:127.0.0.1:'+str(self.port)]
        for item in RESET_REGISTERS.values():args+=['-device',f"loader,addr={item['address']:#x},data={item['value']:#x},data-len=4"]
        self.process=subprocess.Popen(args,env=self.rt['env'])
        try:
            deadline=time.monotonic()+5
            while time.monotonic()<deadline:
                if self.process.poll() is not None:raise RuntimeError('QEMU failed to start')
                try:
                    with socket.create_connection(('127.0.0.1',self.port),timeout=0.1):return self
                except OSError:time.sleep(0.02)
            raise RuntimeError('QEMU debugger did not become ready')
        except BaseException:self.__exit__(None,None,None);raise
    def __exit__(self,*unused):
        if self.process and self.process.poll() is None:
            self.process.terminate()
            try:self.process.wait(timeout=5)
            except subprocess.TimeoutExpired:self.process.kill();self.process.wait()
    def resume(self):
        subprocess.run([str(self.rt['gdb']),'-q','-nx','-batch',str(self.rt['symbols']),'-ex','target remote 127.0.0.1:'+str(self.port),'-ex','detach'],env=self.rt['env'],check=True,timeout=15)
    def debug(self,elf,commands,timeout=45):
        script=self.folder/'commands.gdb';lines=['set pagination off','set confirm off','set remotetimeout 5','target remote 127.0.0.1:'+str(self.port),*commands,'disconnect','quit'];private_write(script,('\n'.join(lines)+'\n').encode());args=[str(self.rt['gdb']),'-q','-nx','-batch',str(elf),'-x',str(script)];child=subprocess.Popen(args,env=self.rt['env'],stdout=subprocess.PIPE,text=True,start_new_session=True,cwd=self.folder)
        try:output,_=child.communicate(timeout=timeout)
        except subprocess.TimeoutExpired:
            os.killpg(child.pid,signal.SIGKILL);output,_=child.communicate();private_write(self.folder/'debugger.txt',output.encode());raise RuntimeError('QEMU/GDB deadline; see '+str(self.folder/'debugger.txt'))
        private_write(self.folder/'debugger.txt',output.encode())
        if child.returncode:raise RuntimeError('Target debugger failed; see '+str(self.folder/'debugger.txt'))
        return output

def main():
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('action',choices=['setup','prepare','test']);parser.add_argument('--device',default='zero-mini');args=parser.parse_args()
    if args.action=='setup':setup();return
    folder,rt=prepare(args.device);print('Virtual device:',folder)
    if args.action=='test':
        sys.path.insert(0,str(ROOT/'tests'));from emulation_suite import run;raise SystemExit(run(folder,rt))
if __name__=='__main__':
    try:main()
    except (ValueError,RuntimeError) as error:raise SystemExit(str(error))
