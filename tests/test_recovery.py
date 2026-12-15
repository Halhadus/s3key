# SPDX-License-Identifier: GPL-3.0-or-later
import hashlib,subprocess,tempfile,unittest,zlib
from pathlib import Path
from unittest.mock import patch
from config import WORKSPACE
import provision,recovery

class RecoveryTests(unittest.TestCase):
    def setUp(self):
        prompt=patch('key_store.getpass.getpass',return_value='test-private-key-passphrase');prompt.start();self.addCleanup(prompt.stop)
    def temporary(self):return tempfile.TemporaryDirectory(dir=WORKSPACE/'env/tmp')
    def header(self):
        data=bytearray(8192);data[0]=0xe9;data[1]=3;data[2]=2;data[3]=0x2f;data[12]=9;data[32]=0x50;return data
    def config(self,path):
        path.parent.mkdir(parents=True,exist_ok=True);path.write_text(''.join('#define CONFIG_'+name+' 1\n' for name in ('SECURE_BOOT_V2_ENABLED','SECURE_FLASH_ENC_ENABLED','SECURE_FLASH_ENCRYPTION_AES256','SECURE_FLASH_ENCRYPTION_MODE_RELEASE','SECURE_ENABLE_SECURE_ROM_DL_MODE'))+'#define CONFIG_PARTITION_TABLE_OFFSET 0xf000\n')
    def test_preparation_is_offline_and_preserves_existing_device_secrets(self):
        with self.temporary() as directory,patch.object(provision,'WORKSPACE',Path(directory)),patch.object(provision,'workspace_init'),patch.object(provision.subprocess,'run') as run:
            with patch('sys.argv',['provision.py','prepare','--device-id','unit-01']):provision.main()
            folder=Path(directory)/'keys/devices/unit-01';before={p.name:p.read_bytes() for p in folder.iterdir()}
            with patch('sys.argv',['provision.py','prepare','--device-id','unit-01']):provision.main()
            self.assertEqual(before,{p.name:p.read_bytes() for p in folder.iterdir()});self.assertEqual(len(before['flash-xts.bin']),64);self.assertEqual(folder.stat().st_mode&0o777,0o700);run.assert_not_called()
    def test_device_identifier_cannot_escape_key_directory(self):
        for value in ('../device','a/b','',None,'a'*65):
            with self.subTest(value=value),self.assertRaises(ValueError):provision.device_folder(value)
    def test_key_burn_uses_explicit_blocks_and_original_xts_half_order(self):
        with self.temporary() as directory:
            folder=Path(directory);key=folder/'flash-xts.bin';key.write_bytes(bytes(range(64)));key.chmod(0o600);temporary=folder/'parts';temporary.mkdir()
            args=provision.flash_key_args(folder,temporary);self.assertEqual(args[::3],['BLOCK_KEY2','BLOCK_KEY3']);self.assertEqual(args[2::3],['XTS_AES_256_KEY_1','XTS_AES_256_KEY_2'])
            for i,path in enumerate(args[1::3]):self.assertEqual(Path(path).read_bytes(),bytes(range(32*i,32*(i+1))));self.assertEqual(Path(path).stat().st_mode&0o777,0o600)
    def test_missing_malformed_or_public_secret_cannot_be_replaced(self):
        with self.temporary() as directory:
            key=Path(directory)/'key.bin'
            with self.assertRaises(FileNotFoundError):provision.secret(key,64)
            key.write_bytes(b'bad');key.chmod(0o600)
            with self.assertRaises(ValueError):provision.secret(key,64,True)
            self.assertEqual(key.read_bytes(),b'bad');key.write_bytes(bytes(64));key.chmod(0o644)
            with self.assertRaises(ValueError):provision.secret(key,64)
            key.chmod(0o600);key.rename(key.with_name('flash-xts.bin'))
            with self.assertRaises(ValueError):provision.flash_key_args(Path(directory),directory)
    def test_signed_image_bounds_chip_flash_mode_and_descriptor(self):
        good=self.header();recovery.validate_bootloader(good)
        variants=[good[:-1],good+bytes(0x10000),good[:4096]]
        for offset,value in [(0,0),(1,0),(2,0),(3,0x3f),(12,0),(32,0x32)]:
            bad=bytearray(good);bad[offset]=value;variants.append(bad)
        for value in variants:
            with self.subTest(size=len(value)),self.assertRaises(ValueError):recovery.validate_bootloader(value)
    def test_permanently_disabled_uart_or_wrong_layout_rejects_recovery(self):
        with self.temporary() as directory:
            path=Path(directory)/'sdkconfig';self.config(path);good=path.read_text();recovery.security_config(path)
            for text in (good+'#define CONFIG_SECURE_DISABLE_ROM_DL_MODE 1\n',good.replace('0xf000','0x8000'),good.replace('#define CONFIG_SECURE_ENABLE_SECURE_ROM_DL_MODE 1','#define CONFIG_SECURE_ENABLE_SECURE_ROM_DL_MODE 0')):
                path.write_text(text)
                with self.assertRaises(ValueError):recovery.security_config(path)
    def test_uart_commands_write_ciphertext_only_without_stub_or_header_patch(self):
        status,write=recovery.uart_commands('/sdk/esptool.py','/dev/ttyUSB0',Path('/workspace/cipher.xts.bin'));self.assertEqual(status[-1],'get_security_info');self.assertEqual(write[-2:],['0x0','/workspace/cipher.xts.bin'])
        for command in (status,write):self.assertIn('--no-stub',command);self.assertIn('no_reset',command);self.assertNotIn('--encrypt',command);self.assertNotIn('--erase-all',command)
        for name in ('--flash_mode','--flash_freq'):self.assertEqual(write[write.index(name)+1],'keep')
        self.assertEqual(write[write.index('--flash_size')+1],'4MB')
    def test_initialization_sets_rom_flash_size_for_partitions_beyond_two_mib(self):
        from layout import PARTITIONS,MACROS
        images=[[(address,Path(name+'.xts.bin')) for name,kind,subtype,address,size,flags in PARTITIONS if flags]]
        status,write=recovery.uart_commands('/sdk/esptool.py','/dev/ttyUSB0',images)
        size=int(write[write.index('--flash_size')+1].removesuffix('MB'))*0x100000
        self.assertEqual(size,MACROS['FLASH_BYTES']);self.assertEqual(status[-1],'get_security_info')
        for name,kind,subtype,address,length,flags in PARTITIONS:
            if flags:self.assertGreater(address+length,0x200000);self.assertLessEqual(address+length,size);self.assertIn(hex(address),write);self.assertIn(name+'.xts.bin',write)
    def fixture(self,directory):
        from cryptography.hazmat.primitives import serialization
        from cryptography.hazmat.primitives.asymmetric import rsa
        base=Path(directory);build=base/'build';self.config(build/'firmware/sdkconfig');folder=base/'keys/devices/unit-01';folder.mkdir(parents=True);(folder/'flash-xts.bin').write_bytes(bytes(range(64)));(folder/'flash-xts.bin').chmod(0o600);key=base/'keys/boot.pem';signing=rsa.generate_private_key(public_exponent=65537,key_size=3072);key.write_bytes(signing.private_bytes(serialization.Encoding.PEM,serialization.PrivateFormat.PKCS8,serialization.BestAvailableEncryption(b'test-private-key-passphrase')));key.chmod(0o600);image=base/'boot.bin';image.write_bytes(self.signed(signing));(base/'env/tmp').mkdir(parents=True);return base,build,image,key
    def signed(self,key,data=None):
        from cryptography.hazmat.primitives import hashes
        from cryptography.hazmat.primitives.asymmetric import padding,utils
        data=self.header() if data is None else data;digest=hashlib.sha256(data[:-4096]).digest();numbers=key.public_key().public_numbers();block=bytearray(1216);block[:4]=b'\xe7\x02\0\0';block[4:36]=digest;block[36:420]=numbers.n.to_bytes(384,'little');block[420:424]=numbers.e.to_bytes(4,'little');block[424:808]=pow(2,6144,numbers.n).to_bytes(384,'little');block[808:812]=((-pow(numbers.n,-1,1<<32))&0xffffffff).to_bytes(4,'little');block[812:1196]=key.sign(digest,padding.PSS(mgf=padding.MGF1(hashes.SHA256()),salt_length=32),utils.Prehashed(hashes.SHA256()))[::-1];block[1196:1200]=zlib.crc32(block[:1196]).to_bytes(4,'little');data[-4096:-4096+1216]=block;return data
    def test_signature_binds_embedded_public_key_and_rom_coefficients(self):
        from cryptography.hazmat.primitives.asymmetric import rsa
        key=rsa.generate_private_key(public_exponent=65537,key_size=3072);good=self.signed(key);self.assertEqual(len(recovery.verify_rsa_signature(good,key)),64)
        for offset in (36,420,424,808):
            bad=bytearray(good);bad[-4096+offset]^=1;bad[-4096+1196:-4096+1200]=zlib.crc32(bad[-4096:-4096+1196]).to_bytes(4,'little')
            with self.subTest(offset=offset),self.assertRaises(ValueError):recovery.verify_rsa_signature(bad,key)
    def test_signed_image_digest_signature_and_crc_tampering(self):
        from cryptography.hazmat.primitives.asymmetric import rsa
        key=rsa.generate_private_key(public_exponent=65537,key_size=3072);good=self.signed(key)
        for offset in (100,-4096+4,-4096+812,-4096+1196):
            bad=bytearray(good);bad[offset]^=1
            if offset==-4096+812:bad[-4096+1196:-4096+1200]=zlib.crc32(bad[-4096:-4096+1196]).to_bytes(4,'little')
            with self.subTest(offset=offset),self.assertRaises(ValueError):recovery.verify_rsa_signature(bad,key)
    def test_signature_failure_never_publishes_ciphertext(self):
        with self.temporary() as directory:
            base,build,image,key=self.fixture(directory)
            with patch.object(recovery,'WORKSPACE',base),patch.object(provision,'WORKSPACE',base),patch.object(recovery,'BUILD',build),patch.object(recovery,'workspace_init'),patch.object(recovery,'host_tool',return_value='/sdk/espsecure.py'),patch.object(recovery.subprocess,'run',side_effect=subprocess.CalledProcessError(1,['verify_signature'])):
                with self.assertRaises(subprocess.CalledProcessError):recovery.prepare('unit-01',image,key)
            self.assertFalse((base/'packages').exists())
    def application(self):
        data=self.header();data[32:36]=bytes.fromhex('3254cdab');data[36:40]=bytes(4);data[48:80]=b'0.1.1'.ljust(32,b'\0');data[80:112]=b's3key'.ljust(32,b'\0');return data
    def test_application_header_rejects_wrong_project_version_security_and_size(self):
        good=self.application();recovery.validate_application(good)
        for offset,value in ((0,0),(2,0),(12,0),(32,0),(36,1),(48,255),(80,ord('X'))):
            bad=bytearray(good);bad[offset]=value
            with self.subTest(offset=offset),self.assertRaises(ValueError):recovery.validate_application(bad)
        for start in (48,80):
            bad=bytearray(good);bad[start:start+32]=b'X'*32
            with self.assertRaises(ValueError):recovery.validate_application(bad)
        with self.assertRaises(ValueError):recovery.validate_application(good+bytes(0x80000))
    def test_application_uart_writes_slots_before_resetting_ota_selection(self):
        commands=recovery.uart_commands('/sdk/esptool.py','/dev/ttyACM0',[[(0x20000,Path('slot0.xts')),(0xa0000,Path('slot1.xts'))],[(0x10000,Path('otadata.xts'))]])
        self.assertEqual(len(commands),3);self.assertEqual(commands[1][-4:],['0x20000','slot0.xts','0xa0000','slot1.xts']);self.assertEqual(commands[2][-2:],['0x10000','otadata.xts'])
        for command in commands:self.assertIn('--no-stub',command);self.assertNotIn('--encrypt',command)
    def test_application_preparation_binds_each_ciphertext_to_its_address(self):
        from cryptography.hazmat.primitives import serialization
        with self.temporary() as directory:
            base,build,image,key=self.fixture(directory);signer=serialization.load_pem_private_key(key.read_bytes(),b'test-private-key-passphrase');image.write_bytes(self.signed(signer,self.application()));calls=[]
            def encrypt(data,xts,address,key=None):calls.append((data,address));return bytes([address//0x10000])*len(data)
            with patch.object(recovery,'WORKSPACE',base),patch.object(provision,'WORKSPACE',base),patch.object(recovery,'BUILD',build),patch.object(recovery,'workspace_init'),patch.object(recovery,'host_tool',return_value='/sdk/espsecure.py'),patch.object(recovery,'encrypt_copy',side_effect=encrypt):images=recovery.prepare_application('unit-01',image,key)
            self.assertEqual([address for _,address in calls],[0x20000,0xa0000,0x10000]);self.assertEqual(calls[-1][0],b'\xff'*8192)
            for group in images:
                for address,path in group:self.assertEqual(path.read_bytes(),bytes([address//0x10000])*(8192 if address==0x10000 else len(image.read_bytes())));self.assertEqual(path.stat().st_mode&0o777,0o600)
    def security(self):return {'chip_id':9,'flags':0x6e5,'flash_crypt_cnt':7,'key_purposes':(8,7,2,3,9,10,12)}
    def test_write_validates_security_before_any_flash_command_and_stops_on_failure(self):
        images=[[(0,Path('boot.xts'))],[(0x20000,Path('slot0.xts')),(0xa0000,Path('slot1.xts'))],[(0x10000,Path('ota.xts'))]]
        with patch.object(recovery,'uart_security',return_value=self.security()),patch.object(recovery.subprocess,'run') as run:
            recovery.write_uart('/tools/esptool.py','/dev/ttyACM0',images);self.assertEqual(run.call_count,3);self.assertEqual([call.args[0][-2] for call in run.call_args_list],['0x0','0xa0000','0x10000'])
        with patch.object(recovery,'uart_security',return_value=self.security()),patch.object(recovery.subprocess,'run',side_effect=subprocess.CalledProcessError(1,['write_flash'])) as run:
            with self.assertRaises(subprocess.CalledProcessError):recovery.write_uart('/tools/esptool.py','/dev/ttyACM0',images)
            self.assertEqual(run.call_count,1)
    def test_write_rejects_incompatible_device_without_flashing(self):
        for changes in ({'chip_id':0},{'flags':0},{'flags':0x6fd},{'flash_crypt_cnt':1},{'key_purposes':(8,7,2,3,10,9)}):
            info=self.security()|changes
            with self.subTest(info=info),patch.object(recovery,'uart_security',return_value=info),patch.object(recovery.subprocess,'run') as run:
                with self.assertRaises(ValueError):recovery.write_uart('/tools/esptool.py','/dev/ttyACM0',[[(0,Path('boot.xts'))]])
                run.assert_not_called()
    def test_cli_combines_bootloader_and_application_after_preparation(self):
        calls=[]
        def boot(*args,**kwargs):calls.append('boot');return Path('boot.xts'),'',''
        def app(*args,**kwargs):calls.append('app');return [[(0x20000,Path('slot0.xts')),(0xa0000,Path('slot1.xts'))],[(0x10000,Path('ota.xts'))]]
        def write(tool,port,images):calls.append('write');self.assertEqual(port,'/dev/ttyACM0');self.assertEqual([address for group in images for address,_ in group],[0,0x20000,0xa0000,0x10000])
        with patch('sys.argv',['recovery.py','--bootloader','--application','--write','--device-id','unit-01','--port','/dev/ttyACM0']),patch.object(recovery,'load_authority') as load,patch.object(recovery,'prepare',side_effect=boot),patch.object(recovery,'prepare_application',side_effect=app),patch.object(recovery,'host_tool',return_value='/tools/esptool.py'),patch.object(recovery,'write_uart',side_effect=write):
            recovery.main();self.assertEqual(calls,['boot','app','write']);load.assert_called_once()
    def test_cli_preparation_failure_never_connects_and_default_remains_offline(self):
        args=['recovery.py','--application','--device-id','unit-01','--port','/dev/ttyACM0']
        with patch('sys.argv',args),patch.object(recovery,'load_authority'),patch.object(recovery,'prepare_application',return_value=[[(0x20000,Path('app.xts'))]]),patch.object(recovery,'host_tool',return_value='/tools/esptool.py'),patch.object(recovery,'write_uart') as write:recovery.main();write.assert_not_called()
        with patch('sys.argv',args+['--write']),patch.object(recovery,'load_authority'),patch.object(recovery,'prepare_application',side_effect=ValueError('Invalid image')),patch.object(recovery,'write_uart') as write:
            with self.assertRaises(ValueError):recovery.main()
            write.assert_not_called()

    def test_initialization_prepares_encrypted_data_and_table_at_fixed_addresses(self):
        from partition import generate
        from layout import MACROS
        with tempfile.TemporaryDirectory(dir=WORKSPACE/'env/tmp') as name:
            root=Path(name);image=root/'build/firmware/partition_table/partition-table.bin';image.parent.mkdir(parents=True);image.write_bytes(generate());device=root/'keys/devices/unit-01';device.mkdir(parents=True);(device/'flash-xts.bin').write_bytes(bytes(64));(device/'flash-xts.bin').chmod(0o600);seen=[]
            def encrypt(data,key,address):seen.append((address,len(data),data));return data
            with patch.object(recovery,'BUILD',root/'build'),patch.object(recovery,'WORKSPACE',root),patch.object(recovery,'device_folder',return_value=device),patch.object(recovery,'encrypt_copy',side_effect=encrypt):
                groups=recovery.prepare_initialization('unit-01');again=recovery.prepare_initialization('unit-01')
            self.assertEqual(groups,again);self.assertEqual([a for group in groups for a,_ in group],[MACROS['STORE_BASE'],MACROS['VAULT_BASE'],MACROS['OBJECT_BASE'],MACROS['PARTITION_TABLE_BASE']]);self.assertEqual([n for _,n,_ in seen[:4]],[MACROS['STORE_END']-MACROS['STORE_BASE'],MACROS['VAULT_SIZE'],MACROS['OBJECT_SIZE'],len(generate())]);self.assertTrue(all(p.stat().st_mode&0o777==0o600 for group in groups for _,p in group));self.assertTrue(all(value==255 for value in seen[0][2]))
    def test_initialize_cli_requires_full_install_and_keeps_ota_selection_last(self):
        args=['recovery.py','--device-id','unit-01','--port','/dev/ttyACM0','--initialize']
        with patch('sys.argv',args),self.assertRaises(SystemExit):recovery.main()
        apps=[[(0x20000,Path('a')),(0xa0000,Path('b'))],[(0x10000,Path('ota'))]];initial=[[(0x120000,Path('credentials')),(0x3c0000,Path('objects'))],[(0xf000,Path('table'))]]
        with patch('sys.argv',args+['--bootloader','--application','--write']),patch.object(recovery,'load_authority'),patch.object(recovery,'prepare',return_value=(Path('boot'),0,0)),patch.object(recovery,'prepare_application',return_value=apps),patch.object(recovery,'prepare_initialization',return_value=initial),patch.object(recovery,'host_tool',return_value='esptool'),patch.object(recovery,'write_uart') as write:
            recovery.main();self.assertEqual([address for group in write.call_args.args[2] for address,_ in group],[0,0x20000,0xa0000,0x120000,0x3c0000,0xf000,0x10000])
