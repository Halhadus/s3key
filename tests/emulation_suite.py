# SPDX-License-Identifier: GPL-3.0-or-later
"""Target-ELF integration tests; invoked explicitly by tools/emulate.py test."""
import hashlib,hmac,json,os,re,shlex,shutil,struct,subprocess,sys,tempfile,time
from pathlib import Path
from config import ROOT,BUILD,WORKSPACE
from emulate import Machine,BOARD,field,private_write
from toolchain import host_tool
SUCCESS=0x3a5a5aa5
FIRMWARE_VERSION=int(re.search(r'^#define FIRMWARE_VERSION (0x[0-9a-fA-F]+)$',(ROOT/'source/release.h').read_text(),re.M)[1],16)
def values(output):return {name:int(value) for name,value in re.findall(r'S3EMU:([A-Za-z0-9_]+)=([0-9]+)',output)}
def check(name,expression):return 'printf "S3EMU:'+name+'=%u\\n",(unsigned)('+str(expression)+')'
def boot_commands(extra=()):return ['hbreak *(s3_clock_init+3)','continue','delete breakpoints',check('entry',1),*extra]

def encrypted_part(source,key,address,folder):
    plain=folder/'input.bin';cipher=folder/'output.bin';private_write(plain,source);subprocess.run([host_tool('espsecure.py'),'encrypt_flash_data','--aes_xts','--keyfile',str(key),'--address',hex(address),'--output',str(cipher),str(plain)],check=True);data=cipher.read_bytes();plain.unlink();cipher.unlink();return data

def run(fixture,rt):
    metadata=json.loads((fixture/'device.json').read_text());build=Path(metadata['build']);identity=Path(metadata['identity']);root=Path(tempfile.mkdtemp(prefix='qemu-',dir=BUILD));root.chmod(0o700);results=[]
    def case(name,base=None):
        folder=root/name;folder.mkdir()
        for source,target in [('initial-flash.bin','flash.bin'),('initial-efuse.bin','efuse.bin')]:shutil.copy2((base or fixture)/(target if base else source),folder/target)
        return folder
    def record(name,function):
        try:function();results.append({'test':name,'status':'PASS'});print('PASS',name,flush=True);return True
        except Exception as error:results.append({'test':name,'status':'FAIL','error':str(error)});print('FAIL',name,str(error),flush=True);return False
    def debug(folder,elf,commands):
        with Machine(folder,rt) as vm:return vm.debug(elf,commands,timeout=180)
    def absent():
        folder=case('missing-roots');private_write(folder/'efuse.bin',bytes(1024));out=debug(folder,build/'bootloader/bootloader.elf',['hbreak bootloader_reset','continue','bt',check('guard_stop',1)]);assert values(out).get('guard_stop')==1 and 'bootloader_after_init' in out;data=(folder/'efuse.bin').read_bytes();assert not field(data,'SECURE_BOOT_EN') and not field(data,'SPI_BOOT_CRYPT_CNT') and not field(data,'DIS_USB_SERIAL_JTAG_DOWNLOAD_MODE') and not field(data,'DIS_USB_OTG_DOWNLOAD_MODE')
    record('unprepared_roots_stop_before_security_transition',absent)
    provisioned=case('first-boot')
    def first_boot():
        out=debug(provisioned,build/'bootloader/bootloader.elf',['hbreak bootloader_after_init','continue',check('spi_reset','*(unsigned int*)0x60002034'),'delete breakpoints','hbreak bootloader_reset','continue','bt',check('transition',1)]);assert values(out).get('spi_reset')==2;assert values(out).get('transition')==1 and 'load_image' in out;data=(provisioned/'efuse.bin').read_bytes()
        for name,wanted in [('SECURE_BOOT_EN',1),('SPI_BOOT_CRYPT_CNT',7),('DIS_PAD_JTAG',1),('DIS_USB_JTAG',1),('ENABLE_SECURITY_DOWNLOAD',1),('DIS_DOWNLOAD_MODE',0),('DIS_USB_SERIAL_JTAG_DOWNLOAD_MODE',1),('DIS_USB_OTG_DOWNLOAD_MODE',1),('SECURE_BOOT_KEY_REVOKE2',1)]:assert field(data,name)==wanted,name
        for i,purpose in enumerate((8,7,2,3,9,10)):
            assert field(data,'KEY_PURPOSE_'+str(i))==purpose;assert field(data,'WR_DIS.BLOCK_KEY'+str(i))==1;assert field(data,'WR_DIS.KEY_PURPOSE_'+str(i))==1
            if i<4:assert field(data,'RD_DIS.BLOCK_KEY'+str(i))==1
        image=(build/'bootloader/bootloader.bin').read_bytes()
        for i in (0,1):assert data[112+32*(4+i):144+32*(4+i)]==hashlib.sha256(image[-4096+1216*i+36:-4096+1216*i+812]).digest()
        assert field(data,'SECURE_VERSION')==0
    initialized=record('first_boot_security_efuses_and_two_digests',first_boot)
    if initialized:
        secured=case('secured',provisioned);shutil.copy2(fixture/'device.json',secured/'device.json')
        def inplace():
            key=provisioned/'key.bin';private_write(key,(identity/'xts-1.bin').read_bytes()+(identity/'xts-2.bin').read_bytes());n=(build/'s3key.bin').stat().st_size;source=provisioned/'app.xts';plain=provisioned/'app.plain';private_write(source,(provisioned/'flash.bin').read_bytes()[0x20000:0x20000+n]);subprocess.run([host_tool('espsecure.py'),'decrypt_flash_data','--aes_xts','--keyfile',str(key),'--address','0x20000','--output',str(plain),str(source)],check=True);actual=plain.read_bytes();expected=(build/'s3key.bin').read_bytes();different=sum(a!=b for a,b in zip(actual,expected))
            for path in (key,source,plain):path.unlink()
            ensure(len(actual)==len(expected))
            if different:raise AssertionError('Flash Encryption integrity mismatch: '+str(different)+' application bytes')
        integrity=record('first_boot_in_place_image_integrity',inplace)
        if integrity:
            def rom_result(folder):return values(debug(folder,rt['symbols'],['hbreak ets_secure_boot_verify_stage_bootloader','continue','finish',check('rom_result','$a10')]))['rom_result']
            record('rom_accepts_trusted_signed_encrypted_bootloader',lambda:ensure(rom_result(case('rom-valid',secured))==SUCCESS))
            def signature_tamper():
                folder=case('rom-tamper',secured);data=bytearray((folder/'flash.bin').read_bytes());signature=(build/'bootloader/bootloader.bin').stat().st_size-4096
                for i in (0,1):data[signature+1216*i+812]^=1
                private_write(folder/'flash.bin',data);ensure(rom_result(folder)!=SUCCESS)
            record('rom_rejects_tampered_bootloader_signatures',signature_tamper)
            def revoked(name,indices,accepted):
                folder=case(name,secured);data=bytearray((folder/'efuse.bin').read_bytes())
                for i in indices:field(data,'SECURE_BOOT_KEY_REVOKE'+str(i),1)
                private_write(folder/'efuse.bin',data);ensure((rom_result(folder)==SUCCESS)==accepted)
            record('standby_authority_survives_current_revocation',lambda:revoked('one-revoked',[0],True))
            record('rom_rejects_both_revoked_authorities',lambda:revoked('both-revoked',[0,1],False))
            def app_rejected():
                folder=case('app-tamper',secured);data=bytearray((folder/'flash.bin').read_bytes());signature=0x20000+(build/'s3key.bin').stat().st_size-4096
                for i in (0,1):data[signature+1216*i+812]^=1
                private_write(folder/'flash.bin',data);out=debug(folder,build/'bootloader/bootloader.elf',['hbreak bootloader_reset','continue','bt',check('app_rejected',1)]);ensure(values(out).get('app_rejected')==1 and 'bootloader_utility_load_boot_image' in out)
            record('bootloader_rejects_tampered_application',app_rejected)
            def app_boot():
                folder=case('app-boot',secured)
                for _ in range(2):ensure(values(debug(folder,build/'s3key.elf',boot_commands())).get('entry')==1)
            record('authenticated_image_entry_and_function_fixture',app_boot)
            record('target_memory_permissions_and_timer_wakeup',lambda:target_runtime(case('runtime',secured),rt,build))
            record('target_efuse_hmac_block_boundaries',lambda:target_hmac(case('hmac',secured),rt,build,identity))
            record('target_crypto_hmac_sealing_rsa_and_ds',lambda:target_crypto(case('crypto',secured),rt,build,identity))
            record('target_encrypted_journal_and_getinfo',lambda:target_store(case('store',secured),rt,build))
            record('target_openpgp_piv_oath_and_encrypted_objects',lambda:target_cards(case('cards',secured),rt,build))
            record('ab_candidate_rollback_and_confirmation',lambda:target_ota(case('ota',secured),rt,build,identity))
            record('rom_uart_bootloader_recovery_and_authenticated_reboot',lambda:target_uart(case('uart-bootloader',secured),rt,build,identity,False))
            record('rom_uart_application_recovery_and_ota_selection',lambda:target_uart(case('uart-application',secured),rt,build,identity,True))
    report={'board':BOARD,'qemu':metadata['qemu'],'qemu_sha256':metadata['qemu_sha256'],'virtual_clock':metadata['virtual_clock'],'uart_clock':'host-paced; no icount','register_resets':metadata['register_resets'],'rom_sha256':metadata['rom_sha256'],'rom_symbols_sha256':metadata['rom_symbols_sha256'],'image_hashes':metadata['images'],'artifacts':str(root),'results':results};destination=WORKSPACE/'reports/emulation';destination.mkdir(parents=True,exist_ok=True);path=destination/(root.name+'.json');private_write(path,(json.dumps(report,indent=2)+'\n').encode());counts={status:sum(row['status']==status for row in results) for status in ('PASS','FAIL')};print('Emulation results:',counts);print('Results:',path);return int(bool(counts['FAIL']))
def ensure(condition):
    if not condition:raise AssertionError('Target observation did not match the expected result; inspect the case debugger output.')

def target_runtime(folder,rt,build):
    commands=[check('protect','s3_memory_protect((void *)&__stack_guard_start,(void *)&__stack_bottom)')]
    for ms in (1,3,5):commands+=['set $before=(unsigned long long)s3_time_us()',f'call s3_wait({ms})',check('wait_'+str(ms),'s3_time_us()-$before')]
    commands+=[check('security','s3_security_check()'),'call s3_watchdog_feed()']
    with Machine(folder,rt) as vm:observed=values(vm.debug(build/'s3key.elf',boot_commands(commands),timeout=90))
    ensure(observed.get('protect')==1 and observed.get('security')==1)
    for ms in (1,3,5):ensure(ms*1000<=observed.get('wait_'+str(ms),0)<ms*1000+1000)

def target_hmac(folder,rt,build,identity):
    sizes=(0,1,3,55,56,63,64,65,119,120,128,129,1024);memory=bytes(range(256))*4+bytes(3072);private_write(folder/'hmac-input.bin',memory);commands=['set $p=(unsigned char*)s3_alloc(4096)','restore hmac-input.bin binary $p']
    for i,n in enumerate(sizes):commands.append(check('hmac_'+str(n),f's3_root_hmac(0,$p,{n},$p+{2048+32*i})'))
    commands+=['dump binary memory hmac-output.bin $p+2048 $p+'+str(2048+32*len(sizes)),check('fault','crypto_fault'),'call s3_free($p)']
    with Machine(folder,rt) as vm:observed=values(vm.debug(build/'s3key.elf',boot_commands(commands),timeout=180))
    ensure(observed.get('fault')==0);output=(folder/'hmac-output.bin').read_bytes();key=(identity/'storage-hmac.bin').read_bytes()
    for i,n in enumerate(sizes):ensure(observed.get('hmac_'+str(n))==1 and output[32*i:32*i+32]==hmac.digest(key,memory[:n],'sha256'))

def target_crypto(folder,rt,build,identity):
    from cryptography.hazmat.primitives import hashes,serialization
    from cryptography.hazmat.primitives.asymmetric import rsa,padding,utils,ec
    from cryptography.hazmat.primitives.ciphers.aead import AESCCM
    from ds import parameters
    key=rsa.generate_private_key(public_exponent=65537,key_size=2048);numbers=key.private_numbers();digest=hashlib.sha256(b'S3Key-QEMU-DS-MPI').digest();memory=bytearray(8192);memory[:3]=b'abc';memory[16:32]=bytes(range(16));memory[32:64]=bytes(range(32));memory[512:2116]=parameters(key,(identity/'ds-hmac.bin').read_bytes(),bytes(range(16)));memory[2200:2456]=numbers.public_numbers.n.to_bytes(256,'big');memory[2456:2459]=numbers.public_numbers.e.to_bytes(3,'big');memory[2464:2592]=numbers.p.to_bytes(128,'big');memory[2592:2720]=numbers.q.to_bytes(128,'big');memory[2720:2976]=numbers.d.to_bytes(256,'big');memory[3000:3032]=digest;private_write(folder/'input.bin',memory)
    commands=[check('init','crypto_init()'),check('extended','crypto_extended_selftest()'),check('ed25519','ed_selftest()'),check('release','s3_security_check()'),check('psram','s3_psram_init()'), 'set $hidden=1','set $i=0','while $i<32','set $hidden=$hidden && (*(unsigned int*)(0x6000709c+4*$i)==0)','set $i=$i+1','end',check('hidden_keys','$hidden'),'set $p=(unsigned char*)s3_alloc(8192)','restore input.bin binary $p',check('hmac','s3_efuse_hmac(0,$p,3,$p+128)'),check('seal','device_secret_seal(1,$p+16,$p+32,$p+160,$p+192)'),check('random','random_bytes($p+256,64)'), 'set $rsa=(mbedtls_rsa_context*)s3_alloc(sizeof(mbedtls_rsa_context))','call mbedtls_rsa_init($rsa)',check('import','s3_rsa_import($rsa,$p+2200,256,$p+2456,3,$p+2464,128,$p+2592,128,$p+2720,256)'),check('ds','s3_ds_sign_sha256((S3DsKey*)($p+512),1,$rsa,1,$p+3000,$p+3200)'),check('mpi','s3_rsa_signature($rsa,1,9,$p+3000,32,$p+3456)'),check('fault','crypto_fault'),'dump binary memory output.bin $p $p+8192','call mbedtls_rsa_free($rsa)','call s3_free($rsa)','call s3_free($p)']
    curves=[ec.SECP256R1(),ec.SECP256K1(),ec.SECP384R1(),ec.SECP521R1(),ec.BrainpoolP256R1(),ec.BrainpoolP384R1(),ec.BrainpoolP512R1()]
    sizes=[32,32,48,66,32,48,64]
    curve_commands=[]
    for index in range(1,8):
        at=4096+(index-1)*512;curve_commands.extend([check('curve_key_'+str(index),f's3_ec_generate({index},$p+{at},$p+{at+66})'),check('curve_sign_'+str(index),f's3_ec_sign({index},$p+{at},$p+3000,32,$p+{at+198})'),check('curve_dh_'+str(index),f's3_ecdh({index},$p+{at},$p+{at+66},$p+{at+330})')])
    insertion=commands.index('dump binary memory output.bin $p $p+8192');commands[insertion:insertion]=curve_commands
    with Machine(folder,rt) as vm:out=values(vm.debug(build/'s3key.elf',boot_commands(commands),timeout=900))
    for name in ('init','extended','ed25519','hidden_keys','hmac','seal','random','import','ds','mpi'):ensure(out.get(name)==1)
    ensure(out.get('fault')==0 and out.get('release')==1 and out.get('psram',0)>=0x1ff000);result=(folder/'output.bin').read_bytes();ensure(result[128:160]==hmac.digest((identity/'storage-hmac.bin').read_bytes(),b'abc','sha256'));sealing=hmac.digest((identity/'storage-hmac.bin').read_bytes(),b'S3Key-storage-root-v1','sha256');ensure(result[160:208]==AESCCM(sealing).encrypt(bytes(range(12)),bytes(range(32)),b'S3Key-store-v2'))
    for offset in (3200,3456):key.public_key().verify(result[offset:offset+256],digest,padding.PSS(mgf=padding.MGF1(hashes.SHA256()),salt_length=32),utils.Prehashed(hashes.SHA256()))
    ensure(len(set(result[256:320]))>1)
    for index,(curve,size) in enumerate(zip(curves,sizes),1):
        for operation in ('key','sign','dh'):ensure(out.get('curve_'+operation+'_'+str(index))==1)
        at=4096+(index-1)*512;private=ec.derive_private_key(int.from_bytes(result[at:at+size],'big'),curve);public=ec.EllipticCurvePublicKey.from_encoded_point(curve,b'\x04'+result[at+66:at+66+2*size]);ensure(public.public_numbers()==private.public_key().public_numbers());raw=result[at+198:at+198+2*size];signature=utils.encode_dss_signature(int.from_bytes(raw[:size],'big'),int.from_bytes(raw[size:],'big'));public.verify(signature,digest,ec.ECDSA(utils.Prehashed(hashes.SHA256())));ensure(result[at+330:at+330+size]==private.exchange(ec.ECDH(),public))

def target_store(folder,rt,build):
    outputs=[];objects_before=(folder/'flash.bin').read_bytes()[0x3c0000:]
    for turn in range(2):
        commands=[check('init','crypto_init()'),"set variable 'platform.c'::psram_bytes=s3_psram_init()",check('psram',"'platform.c'::psram_bytes"),"set variable 'platform.c'::store_ready=('platform.c'::psram_bytes==2097152)",check('load','storage_load()'),check('healthy','storage_ok'), 'set $p=(unsigned char*)s3_alloc(8192)',check('objects_read','flash_read_safe(0x3c0000,$p,16)'),check('objects_write','flash_write_safe(0x3c0000,$p,16)'),check('objects_erase','flash_erase_safe(0x3c0000)'),'set *$p=4',check('info_size','ctap_request($p,1,$p+1024)'), 'call hash256(state.master_key,32,$p+5120)','dump binary memory master'+str(turn)+'.sha256 $p+5120 $p+5152','dump binary memory '+('output'+str(turn)+'.bin')+' $p+1024 $p+5120','call s3_free($p)']
        with Machine(folder,rt) as vm:out=values(vm.debug(build/'s3key.elf',boot_commands(commands),timeout=90))
        ensure(out.get('init')==1 and out.get('psram')==2097152 and out.get('load')==1 and out.get('healthy')==1 and 1<out.get('info_size',0)<=4096);ensure(all(out.get('objects_'+op)==0 for op in ('read','write','erase')));outputs.append((folder/('output'+str(turn)+'.bin')).read_bytes()[:out['info_size']])
    ensure((folder/'flash.bin').read_bytes()[0x3c0000:]==objects_before)
    import cbor2
    for output in outputs:ensure(output[0]==0 and 'FIDO_2_3' in cbor2.loads(output[1:])[1])
    ensure((folder/'master0.sha256').read_bytes()==(folder/'master1.sha256').read_bytes());decoded=[cbor2.loads(output[1:]) for output in outputs];ensure({k:v for k,v in decoded[0].items() if k not in (25,30)}=={k:v for k,v in decoded[1].items() if k not in (25,30)})

def target_ota(folder,rt,build,identity):
    key=folder/'key.bin';private_write(key,(identity/'xts-1.bin').read_bytes()+(identity/'xts-2.bin').read_bytes());image=encrypted_part((build/'s3key.bin').read_bytes(),key,0xa0000,folder);key.unlink();flash=bytearray((folder/'flash.bin').read_bytes());flash[0xa0000:0xa0000+len(image)]=image;private_write(folder/'flash.bin',flash)
    def boot(extra=()):
        with Machine(folder,rt) as vm:return values(vm.debug(build/'s3key.elf',boot_commands(extra)))
    selected=boot([check('select','image_select(image_next())')]);ensure(selected.get('select')==0);before=(folder/'efuse.bin').read_bytes();candidate_flash=(folder/'flash.bin').read_bytes();candidate=boot([check('running','image_running()->address')]);ensure(candidate.get('running')==0xa0000);rolled_back=boot([check('running','image_running()->address')]);ensure(rolled_back.get('running')==0x20000)
    private_write(folder/'flash.bin',candidate_flash);confirmed=boot([check('running','image_running()->address'),check('confirm','image_confirm()')]);ensure(confirmed.get('running')==0xa0000 and confirmed.get('confirm')==0);ensure(boot([check('running','image_running()->address')]).get('running')==0xa0000);ensure((folder/'efuse.bin').read_bytes()==before)

def target_uart(folder,rt,build,identity,application):
    workspace=folder/'workspace';config=workspace/'build/firmware/sdkconfig';config.parent.mkdir(parents=True);shutil.copy2(build/'sdkconfig',config);key=workspace/'keys/devices/virtual/flash-xts.bin';private_write(key,(identity/'xts-1.bin').read_bytes()+(identity/'xts-2.bin').read_bytes());before=(folder/'flash.bin').read_bytes();efuses=(folder/'efuse.bin').read_bytes()
    from signing import load_key
    from cryptography.hazmat.primitives import serialization
    public=folder/'signer-public.pem';private_write(public,load_key(WORKSPACE/'keys/secure-boot.pem').public_key().public_bytes(serialization.Encoding.PEM,serialization.PublicFormat.SubjectPublicKeyInfo))
    with Machine(folder,rt,download=True) as vm:
        port=f'socket://127.0.0.1:{vm.uart_port}';args=[sys.executable,str(ROOT/'tools/recovery.py'),'--device-id','virtual','--port',port,'--image',str(build/('s3key.bin' if application else 'bootloader/bootloader.bin')),'--key',str(public)]
        if application:args.append('--application')
        output=subprocess.check_output(args,env=dict(rt['env'],S3KEY_WORKSPACE=str(workspace),S3KEY_PYTHON_ENV=str(Path(host_tool('esptool.py')).parent.parent)),text=True);private_write(folder/'preparation.txt',output.encode());commands=[]
        prefix=shlex.quote(host_tool('esptool.py'))+' '
        for line in output.splitlines():
            if line.startswith(prefix):commands.append(shlex.split(line))
        ensure(len(commands)==(3 if application else 2));vm.resume()
        for command in commands:subprocess.run(command,env=rt['env'],check=True,timeout=180)
    after=(folder/'flash.bin').read_bytes();ensure(after[0xf000:0x10000]==before[0xf000:0x10000] and after[0x120000:]==before[0x120000:] and (folder/'efuse.bin').read_bytes()==efuses)
    if application:ensure(after[:0xf000]==before[:0xf000])
    else:ensure(after[0x10000:]==before[0x10000:])
    with Machine(folder,rt) as vm:out=values(vm.debug(build/'s3key.elf',boot_commands([check('running','image_running()->address')])))
    ensure(out.get('entry')==1 and out.get('running')==0x20000)

def target_cards(folder,rt,build):
    from cryptography.hazmat.primitives.asymmetric import ed25519
    from cryptography.hazmat.primitives import serialization
    from card import tlv
    seed=bytes(range(32));message=b'S3Key OpenPGP target';aid_pgp=bytes.fromhex('d27600012401');aid_oath=bytes.fromhex('a0000005272101');aid_piv=bytes.fromhex('a000000308000010000100')
    def apdu(ins,p1=0,p2=0,data=b''):
        return bytes([0,ins,p1,p2])+(bytes([len(data)])+data if data else b'')
    requests=[apdu(0xa4,4,0,aid_pgp),apdu(0x20,0,0x83,b'12345678'),apdu(0xda,0,0xc1,bytes.fromhex('162b06010401da470f01')),apdu(0xdb,0x3f,255,tlv(0x4d,b'\xb6\0'+tlv(0x7f48,b'\x92\x20')+tlv(0x5f48,seed))),apdu(0x20,0,0x81,b'123456'),apdu(0x2a,0x9e,0x9a,message),apdu(0xa4,4,0,aid_piv),apdu(0xfd),apdu(0xa4,4,0,aid_oath),apdu(1,data=tlv(0x71,b'target')+tlv(0x73,b'\x11\x06'+b'12345678901234567890')),apdu(0xa2,0,1,tlv(0x71,b'target'))]
    for turn in range(2):
        active=requests if not turn else [apdu(0xa4,4,0,aid_pgp),apdu(0xca,0,0x7a),apdu(0xa4,4,0,aid_oath),apdu(0xa2,0,1,tlv(0x71,b'target'))]
        memory=bytearray(8192);offsets=[]
        for data in active:offsets.append(len(offsets)*256);memory[offsets[-1]:offsets[-1]+len(data)]=data
        private_write(folder/'cards-input.bin',memory)
        commands=[check('crypto','crypto_init()'),"set variable 'platform.c'::psram_bytes=s3_psram_init()",check('psram',"'platform.c'::psram_bytes"),"set variable 'platform.c'::store_ready=('platform.c'::psram_bytes==2097152)","set variable 'platform.c'::object_region_ready=('platform.c'::psram_bytes==2097152)",check('fido','storage_load()'),'call s3_window_spill()',check('objects','objects_init()'),'call s3_window_spill()','set variable application_ready=1','set variable recovery_mode=0',"set $p=(unsigned char*)&'ccid.c'::receive","set $q=(unsigned char*)&'ccid.c'::reply",check('scratch','(unsigned)$p>=0x3fc80000 && (unsigned)$q>=0x3fc80000 && (unsigned)$p+8192<0x3fd00000 && (unsigned)$q+8192<0x3fd00000'),'restore cards-input.bin binary $p']
        for i,(data,offset) in enumerate(zip(active,offsets)):
            commands.extend(['call s3_window_spill()',check('size_'+str(i),f'smartcard_request($p+{offset},{len(data)},$q)'),f'dump binary memory response-{turn}-{i}.bin $q $q+4096'])
        commands.append(check('fault','crypto_fault'))
        with Machine(folder,rt) as vm:observed=values(vm.debug(build/'s3key.elf',boot_commands(commands),timeout=900))
        ensure(observed.get('crypto')==1 and observed.get('psram')==2097152 and observed.get('fido')==1 and observed.get('objects')==1 and observed.get('scratch')==1 and observed.get('fault')==0);responses=[]
        for i in range(len(active)):
            n=observed['size_'+str(i)];answer=(folder/f'response-{turn}-{i}.bin').read_bytes()[:n];ensure(answer[-2:]==b'\x90\0');responses.append(answer[:-2])
        if not turn:
            ed25519.Ed25519PrivateKey.from_private_bytes(seed).public_key().verify(responses[5],message);ensure(responses[7]==FIRMWARE_VERSION.to_bytes(3,'big'));ensure(int.from_bytes(responses[-1][3:7],'big')%1000000==755224)
        else:ensure(responses[1]==bytes.fromhex('9303000001'));ensure(int.from_bytes(responses[-1][3:7],'big')%1000000==287082)
