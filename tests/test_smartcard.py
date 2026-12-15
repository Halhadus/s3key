# SPDX-License-Identifier: GPL-3.0-or-later
import ctypes,hashlib,hmac,re,struct,unittest
from cryptography.hazmat.primitives import hashes,serialization
from cryptography.hazmat.primitives.asymmetric import ec,ed25519,padding,rsa,x25519,utils
from cryptography.hazmat.primitives.ciphers import Cipher,algorithms,modes
from cryptography.hazmat.decrepit.ciphers.algorithms import TripleDES
from cryptography import x509
from build_service import build,ROOT
PGP=bytes.fromhex('d27600012401');PIV=bytes.fromhex('a000000308000010000100');OATH=bytes.fromhex('a0000005272101')
def tlv(tag,value):
    b=tag.to_bytes((tag.bit_length()+7)//8,'big');n=len(value);return b+(bytes([n]) if n<128 else bytes([0x81,n]) if n<256 else b'\x82'+n.to_bytes(2,'big'))+value
def parse(data):
    result=[]
    while data:
        at=1;tag=data[0]
        if tag&31==31:
            while True:
                b=data[at];tag=tag<<8|b;at+=1
                if not b&128:break
        n=data[at];at+=1
        if n&128:k=n&127;n=int.from_bytes(data[at:at+k],'big');at+=k
        if at+n>len(data):raise ValueError('Truncated TLV')
        result.append((tag,data[at:at+n]));data=data[at+n:]
    return result
class SmartCardTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):cls.lib=ctypes.CDLL(str(build()));cls.lib.object_get.argtypes=[ctypes.c_uint32,ctypes.c_void_p,ctypes.c_uint,ctypes.POINTER(ctypes.c_uint)];cls.lib.object_put.argtypes=[ctypes.c_uint32,ctypes.c_void_p,ctypes.c_uint]
    def setUp(self):self.lib.model_card_blank()
    def request(self,ins,p1=0,p2=0,data=b'',le=None,cla=0,expected=0x9000):
        packet=bytes([cla,ins,p1,p2])
        if data:packet+=(bytes([len(data)]) if len(data)<256 else b'\0'+len(data).to_bytes(2,'big'))+data
        if le is not None:packet+=(le.to_bytes(2,'big') if len(data)>=256 else bytes([le&255]))
        out=ctypes.create_string_buffer(8300);n=self.lib.smartcard_request(packet,len(packet),out);self.assertGreaterEqual(n,2);self.assertLessEqual(n,8194);answer=out.raw[:n];self.assertEqual(int.from_bytes(answer[-2:],'big'),expected,packet[:12].hex()+' -> '+answer[-2:].hex());return answer[:-2]
    def select(self,aid):return self.request(0xa4,4,0,aid)
    def verify(self,ref,pin):return self.request(0x20,0,ref,pin)
    def mgmt(self,key=bytes(range(1,9))*3,algorithm=3):
        value=dict(parse(dict(parse(self.request(0x87,algorithm,0x9b,tlv(0x7c,tlv(0x80,b'')))))[0x7c]))[0x80]
        cipher=Cipher(TripleDES(key) if algorithm==3 else algorithms.AES(key),modes.ECB());w=cipher.decryptor().update(value);challenge=bytes(range(len(value)));reply=self.request(0x87,algorithm,0x9b,tlv(0x7c,tlv(0x80,w)+tlv(0x81,challenge)));self.assertEqual(dict(parse(dict(parse(reply))[0x7c]))[0x82],cipher.encryptor().update(challenge))
    def generate_piv(self,slot=0x9c,algorithm=0x11,pin=2,touch=1):return self.request(0x47,0,slot,tlv(0xac,tlv(0x80,bytes([algorithm]))+tlv(0xaa,bytes([pin]))+tlv(0xab,bytes([touch]))))
    def object_read(self,key):
        out=ctypes.create_string_buffer(8192);n=ctypes.c_uint();r=self.lib.object_get(key,out,8192,ctypes.byref(n));return r,out.raw[:n.value]
    def test_application_version_responses_match_release(self):
        version=bytes(map(int,re.search(r'^#define VERSION "([0-9.]+)"$',(ROOT/'source/release.h').read_text(),re.M)[1].split('.')))
        self.select(PGP);self.assertEqual(self.request(0xf1),version);self.select(PIV);self.assertEqual(self.request(0xfd),bytes([5,7,4]));self.assertEqual(dict(parse(self.select(OATH)))[0x79],version)
    def test_application_selection_and_authorization_do_not_cross(self):
        self.select(PGP);self.verify(0x83,b'12345678');self.select(PIV);self.request(0x47,0,0x9c,tlv(0xac,tlv(0x80,b'\x11')),expected=0x6982);self.select(PGP);self.request(0x47,0x80,0,b'\xb6\0',expected=0x6982)
    def test_openpgp_data_objects_and_algorithm_inventory(self):
        self.select(PGP);app=dict(parse(self.request(0xca,0,0x6e)));self.assertEqual(app[0x4f][:8],PGP+b'\x03\x04');discretionary=dict(parse(app[0x73]));self.assertEqual(discretionary[0xc4],bytes([0,127,127,127,3,0,3]));self.assertEqual(len(discretionary[0xc5]),60);self.assertEqual(len([t for t,v in parse(self.request(0xca,0,0xfa)) if t==0xc1]),11)
    def test_openpgp_pin_retries_persist_and_unblock(self):
        self.select(PGP)
        for left in (2,1,0):self.request(0x20,0,0x81,b'badpin',expected=0x63c0|left)
        self.lib.model_card_reboot();self.select(PGP);self.request(0x20,0,0x81,b'123456',expected=0x6983);self.verify(0x83,b'12345678');self.request(0x2c,2,0x81,b'987654');self.verify(0x81,b'987654')
    def test_openpgp_ed25519_import_sign_and_one_shot_pin(self):
        self.select(PGP);self.verify(0x83,b'12345678');self.request(0xda,0,0xc1,bytes.fromhex('162b06010401da470f01'));seed=bytes(range(32));material=tlv(0x4d,b'\xb6\0'+tlv(0x7f48,b'\x92\x20')+tlv(0x5f48,seed));self.request(0xdb,0x3f,0xff,material);public=dict(parse(dict(parse(self.request(0x47,0x81,0,b'\xb6\0')))[0x7f49]))[0x86];self.assertEqual(public,b'\x40'+ed25519.Ed25519PrivateKey.from_private_bytes(seed).public_key().public_bytes_raw());self.verify(0x81,b'123456');sig=self.request(0x2a,0x9e,0x9a,b'example');ed25519.Ed25519PublicKey.from_public_bytes(public[1:]).verify(sig,b'example');self.request(0x2a,0x9e,0x9a,b'example',expected=0x6982);self.assertEqual(dict(parse(self.request(0xca,0,0x7a)))[0x93],b'\0\0\x01')
    def test_openpgp_rsa_import_sign_and_decipher(self):
        private=rsa.generate_private_key(65537,2048);numbers=private.private_numbers();self.select(PGP);self.verify(0x83,b'12345678');parts=b'\x91\x03\x92\x81\x80\x93\x81\x80';material=b'\x01\0\x01'+numbers.p.to_bytes(128,'big')+numbers.q.to_bytes(128,'big')
        for slot in (0xb6,0xb8):self.request(0xdb,0x3f,0xff,tlv(0x4d,bytes([slot,0])+tlv(0x7f48,parts)+tlv(0x5f48,material)))
        digest=hashlib.sha256(b'message').digest();digestinfo=bytes.fromhex('3031300d060960864801650304020105000420')+digest;self.verify(0x81,b'123456');sig=self.request(0x2a,0x9e,0x9a,digestinfo);private.public_key().verify(sig,digest,padding.PKCS1v15(),utils.Prehashed(hashes.SHA256()));self.verify(0x82,b'123456');cipher=private.public_key().encrypt(b'secret',padding.PKCS1v15());self.assertEqual(self.request(0x2a,0x80,0x86,b'\0'+cipher),b'secret')
    def test_ds_openpgp_and_piv_import_sign_decipher_and_reboot(self):
        from ds import identity
        private=rsa.generate_private_key(65537,2048);blob=identity(private,bytes(range(32)),bytes(range(16)));digest=hashlib.sha256(b'DS application').digest();digestinfo=bytes.fromhex('3031300d060960864801650304020105000420')+digest
        self.select(PGP);self.request(0xf3,1,data=blob,expected=0x6982);self.verify(0x83,b'12345678')
        for slot in (1,2):self.request(0xf3,slot,data=blob)
        self.lib.model_card_reboot();self.select(PGP);self.verify(0x81,b'123456');sig=self.request(0x2a,0x9e,0x9a,digestinfo);private.public_key().verify(sig,digest,padding.PKCS1v15(),utils.Prehashed(hashes.SHA256()));self.verify(0x82,b'123456');cipher=private.public_key().encrypt(b'DS secret',padding.PKCS1v15());self.assertEqual(self.request(0x2a,0x80,0x86,b'\0'+cipher),b'DS secret')
        self.select(PIV);self.request(0xf3,0,0x9c,blob,expected=0x6982);self.mgmt();self.request(0xf3,0,0x9c,blob+tlv(0xaa,b'\x02')+tlv(0xab,b'\x01'));self.verify(0x80,b'123456\xff\xff');encoded=b'\0\x01'+b'\xff'*(256-len(digestinfo)-3)+b'\0'+digestinfo;answer=self.request(0x87,7,0x9c,tlv(0x7c,tlv(0x82,b'')+tlv(0x81,encoded)));sig=dict(parse(dict(parse(answer))[0x7c]))[0x82];private.public_key().verify(sig,digest,padding.PKCS1v15(),utils.Prehashed(hashes.SHA256()))
    def test_ds_import_checks_device_binding_and_public_key(self):
        from ds import identity
        private=rsa.generate_private_key(65537,2048);self.select(PIV);self.mgmt();wrong=identity(private,b'X'*32,bytes(16));self.request(0xf3,0,0x9c,wrong,expected=0x6a80);self.request(0xf7,0,0x9c,expected=0x6a88);self.assertEqual(ctypes.c_int.in_dll(self.lib,'crypto_fault').value,0);self.request(0xf3,0,0x9c,identity(private,bytes(range(32)),bytes(16)))
    def test_ds_failed_replacement_preserves_openpgp_key_and_attributes(self):
        from ds import identity
        private=rsa.generate_private_key(65537,2048);blob=identity(private,bytes(range(32)),bytes(16));self.select(PGP);self.verify(0x83,b'12345678');self.request(0xf3,1,data=blob+tlv(0xab,b'\x02'));before=self.object_read(0x01001000)[1];self.request(0xf3,1,data=identity(rsa.generate_private_key(65537,3072),b'X'*32,bytes(16)),expected=0x6a80);self.assertEqual(self.object_read(0x01001000)[1],before);self.request(0xf3,1,data=blob+tlv(0xab,b'\0'),expected=0x6a80);self.assertEqual(self.object_read(0x01001000)[1],before)
    def test_openpgp_rsa_import_rejects_ec_public_component(self):
        private=rsa.generate_private_key(65537,2048).private_numbers();self.select(PGP);self.verify(0x83,b'12345678');parts=b'\x91\x03\x92\x81\x80\x93\x81\x80\x99\x01';material=b'\x01\0\x01'+private.p.to_bytes(128,'big')+private.q.to_bytes(128,'big')+b'X';self.request(0xdb,0x3f,255,tlv(0x4d,b'\xb6\0'+tlv(0x7f48,parts)+tlv(0x5f48,material)),expected=0x6a80);self.request(0x47,0x81,0,b'\xb6\0',expected=0x6a88)
    def test_openpgp_lazy_attestation_uses_configured_issuer_algorithm(self):
        self.select(PGP);self.verify(0x83,b'12345678');self.request(0xda,0,0xc1,bytes.fromhex('132a8648ce3d030107'));self.request(0x47,0x80,0,b'\xb6\0');self.request(0xda,0,0xda,bytes.fromhex('010800002000'));self.request(0xfb,1,cla=0x80);root=x509.load_der_x509_certificate(self.request(0xca,0,0xfc));self.assertIsInstance(root.public_key(),rsa.RSAPublicKey);self.assertEqual(root.public_key().key_size,2048)
    def test_openpgp_p256_generate_sign_and_touch(self):
        self.select(PGP);self.verify(0x83,b'12345678');self.request(0xda,0,0xc1,bytes.fromhex('132a8648ce3d030107'));public=dict(parse(dict(parse(self.request(0x47,0x80,0,b'\xb6\0')))[0x7f49]))[0x86];self.request(0xda,0,0xd6,b'\x02\x20');self.request(0xda,0,0xd6,b'\0\x20',expected=0x6a80);self.verify(0x81,b'123456');self.lib.model_card_presence(0);self.request(0x2a,0x9e,0x9a,bytes(32),expected=0x6600);self.lib.model_card_presence(1);sig=self.request(0x2a,0x9e,0x9a,bytes(32));ec.EllipticCurvePublicKey.from_encoded_point(ec.SECP256R1(),public).verify(utils.encode_dss_signature(int.from_bytes(sig[:32],'big'),int.from_bytes(sig[32:],'big')),bytes(32),ec.ECDSA(utils.Prehashed(hashes.SHA256())))
    def test_openpgp_x25519_import_and_agreement(self):
        self.select(PGP);self.verify(0x83,b'12345678');self.request(0xda,0,0xc2,bytes.fromhex('122b060104019755010501'));private=x25519.X25519PrivateKey.generate();raw=private.private_bytes_raw();self.request(0xdb,0x3f,0xff,tlv(0x4d,b'\xb8\0'+tlv(0x7f48,b'\x92\x20')+tlv(0x5f48,raw[::-1])));peer=x25519.X25519PrivateKey.generate();self.verify(0x82,b'123456');answer=self.request(0x2a,0x80,0x86,tlv(0xa6,tlv(0x7f49,tlv(0x86,b'\x40'+peer.public_key().public_bytes_raw()))));self.assertEqual(answer,private.exchange(peer.public_key()))
    def test_openpgp_certificates_private_objects_and_aes(self):
        self.select(PGP);self.verify(0x83,b'12345678');self.request(0xda,0x7f,0x21,b'certificate');self.assertEqual(self.request(0xca,0x7f,0x21),b'certificate');self.request(0xa5,1,4,tlv(0x60,tlv(0x5c,b'\x7f\x21')));self.assertEqual(self.request(0xca,0x7f,0x21),b'');self.request(0xda,0,0xd5,bytes(range(32)));self.verify(0x82,b'123456');plain=bytes(range(64));cipher=self.request(0x2a,0x86,0x80,plain);self.assertEqual(self.request(0x2a,0x80,0x86,cipher),plain)
    def test_openpgp_kdf_and_lifecycle_reset(self):
        self.select(PGP);self.verify(0x83,b'12345678');kdf=tlv(0x81,b'\x03')+tlv(0x82,b'\x08')+tlv(0x83,(65536).to_bytes(4,'big'))+tlv(0x84,b'12345678')+tlv(0x86,b'87654321')+tlv(0x87,b'A'*32)+tlv(0x88,b'B'*32);self.request(0xda,0,0xf9,kdf);self.assertNotIn(0x87,dict(parse(self.request(0xca,0,0xf9))));self.assertNotIn(0x88,dict(parse(self.request(0xca,0,0xf9))));self.verify(0x81,b'A'*32);self.verify(0x83,b'B'*32);self.request(0xe6);self.request(0xca,0,0x4f,expected=0x6285);self.request(0x44);self.verify(0x81,b'123456')
    def test_piv_management_mutual_auth_and_p256_sign(self):
        self.select(PIV);self.mgmt();pub=dict(parse(dict(parse(self.generate_piv()))[0x7f49]))[0x86];self.verify(0x80,b'123456\xff\xff');digest=hashlib.sha256(b'PIV').digest();sig=dict(parse(dict(parse(self.request(0x87,0x11,0x9c,tlv(0x7c,tlv(0x82,b'')+tlv(0x81,digest)))))[0x7c]))[0x82];ec.EllipticCurvePublicKey.from_encoded_point(ec.SECP256R1(),pub).verify(sig,digest,ec.ECDSA(utils.Prehashed(hashes.SHA256())))
    def test_piv_aes_management_and_failed_witness(self):
        self.select(PIV);self.mgmt();key=bytes(range(32));self.request(0xff,255,255,b'\x0c\x9b\x20'+key);self.select(PIV);self.mgmt(key,0x0c);self.request(0x87,0x0c,0x9b,tlv(0x7c,tlv(0x80,b'0'*16)+tlv(0x81,b'1'*16)),expected=0x6a80);self.request(0x47,0,0x9c,tlv(0xac,tlv(0x80,b'\x11')),expected=0x6982)
    def test_piv_pin_always_and_touch_enforced(self):
        self.select(PIV);self.mgmt();self.generate_piv(pin=3,touch=2);self.verify(0x80,b'123456\xff\xff');self.lib.model_card_presence(0);request=tlv(0x7c,tlv(0x82,b'')+tlv(0x81,bytes(32)));self.request(0x87,0x11,0x9c,request,expected=0x6985);self.lib.model_card_presence(1);self.request(0x87,0x11,0x9c,request,expected=0x6982);self.verify(0x80,b'123456\xff\xff');self.request(0x87,0x11,0x9c,request)
    def test_piv_touch_cache_is_invalidated_when_slot_key_changes(self):
        self.select(PIV);self.mgmt();self.generate_piv(pin=1,touch=3);request=tlv(0x7c,tlv(0x82,b'')+tlv(0x81,bytes(32)));self.request(0x87,0x11,0x9c,request);self.lib.model_card_presence(0);self.request(0x87,0x11,0x9c,request);self.generate_piv(pin=1,touch=3);self.request(0x87,0x11,0x9c,request,expected=0x6985)
    def test_piv_attestation_enforces_issuer_pin_and_touch_policy(self):
        self.select(PIV);self.mgmt();self.generate_piv();self.generate_piv(0xf9,pin=3,touch=2);self.request(0xf9,0x9c,expected=0x6982);self.verify(0x80,b'123456\xff\xff');self.lib.model_card_presence(0);self.request(0xf9,0x9c,expected=0x6985);self.lib.model_card_presence(1);self.request(0xf9,0x9c,expected=0x6982);self.verify(0x80,b'123456\xff\xff');x509.load_der_x509_certificate(self.request(0xf9,0x9c));self.request(0xf9,0x9c,expected=0x6982)
    def test_piv_rsa_import_raw_private_operation_and_metadata(self):
        private=rsa.generate_private_key(65537,2048);numbers=private.private_numbers();self.select(PIV);self.mgmt();self.request(0xfe,7,0x9d,tlv(1,numbers.p.to_bytes(128,'big'))+tlv(2,numbers.q.to_bytes(128,'big')));metadata=dict(parse(self.request(0xf7,0,0x9d)));self.assertEqual(metadata[1],b'\x07');self.assertEqual(metadata[3],b'\x02');self.verify(0x80,b'123456\xff\xff');cipher=private.public_key().encrypt(b'private',padding.PKCS1v15());raw=dict(parse(dict(parse(self.request(0x87,7,0x9d,tlv(0x7c,tlv(0x82,b'')+tlv(0x81,cipher)))))[0x7c]))[0x82];self.assertEqual(raw,pow(int.from_bytes(cipher,'big'),numbers.d,numbers.public_numbers.n).to_bytes(256,'big'))
    def test_piv_certificates_move_delete_and_attestation(self):
        self.select(PIV);self.mgmt();self.generate_piv();self.request(0xdb,0x3f,255,tlv(0x5c,bytes.fromhex('5fc10a'))+tlv(0x53,tlv(0x70,b'certificate')));self.assertEqual(dict(parse(self.request(0xcb,0x3f,255,tlv(0x5c,bytes.fromhex('5fc10a')))))[0x53],tlv(0x70,b'certificate'));cert=x509.load_der_x509_certificate(self.request(0xf9,0x9c));self.assertIsInstance(cert.public_key(),ec.EllipticCurvePublicKey);root_object=dict(parse(self.request(0xcb,0x3f,255,tlv(0x5c,bytes.fromhex('5fff01')))))[0x53];root=x509.load_der_x509_certificate(dict(parse(root_object))[0x70]);root.public_key().verify(cert.signature,cert.tbs_certificate_bytes,ec.ECDSA(hashes.SHA256()));self.request(0xf6,0x82,0x9c);self.request(0xf7,0,0x9c,expected=0x6a88);self.request(0xf7,0,0x82);self.request(0xf6,255,0x82);self.request(0xf7,0,0x82,expected=0x6a88)
    def test_oath_rfc4226_hotp_and_reboot_counter(self):
        self.select(OATH);self.request(1,data=tlv(0x71,b'hotp')+tlv(0x73,b'\x11\x06'+b'12345678901234567890'));expected=['755224','287082','359152','969429','338314','254676','287922','162583','399871','520489']
        for value in expected:
            answer=dict(parse(self.request(0xa2,0,1,tlv(0x71,b'hotp'))))[0x76];self.assertEqual(str(int.from_bytes(answer[1:],'big')%1000000).zfill(6),value)
        self.lib.model_card_reboot();self.select(OATH);answer=dict(parse(self.request(0xa2,0,1,tlv(0x71,b'hotp'))))[0x76];self.assertEqual(int.from_bytes(answer[1:],'big')%1000000,403154)
    def test_oath_rfc6238_sha1_sha256_sha512(self):
        self.select(OATH)
        for alg,size,expected in ((1,20,94287082),(2,32,46119246),(3,64,90693936)):
            name=bytes([48+alg]);self.request(1,data=tlv(0x71,name)+tlv(0x73,bytes([0x20|alg,8])+(b'1234567890'*7)[:size]));answer=dict(parse(self.request(0xa2,0,1,tlv(0x71,name)+tlv(0x74,(59//30).to_bytes(8,'big')))))[0x76];self.assertEqual(int.from_bytes(answer[1:],'big')%100000000,expected)
    def test_oath_program_counts_preserve_hotp_and_totp_persistence(self):
        self.select(OATH)
        for name,kind,properties in ((b'hotp',0x11,b''),(b'totp',0x21,b''),(b'increasing',0x21,b'\x78\x01')):self.request(1,data=tlv(0x71,name)+tlv(0x73,bytes([kind,6])+b'12345678901234567890')+properties)
        programs=self.lib.model_card_program_bytes();erases=self.lib.model_card_erase_count()
        for expected in (755224,287082):
            answer=dict(parse(self.request(0xa2,0,1,tlv(0x71,b'hotp'))))[0x76];self.assertEqual(int.from_bytes(answer[1:],'big')%1000000,expected)
        self.assertEqual(self.lib.model_card_program_bytes(),programs+160);programs+=160
        for step in (1,1,2):self.request(0xa2,0,1,tlv(0x71,b'totp')+tlv(0x74,step.to_bytes(8,'big')))
        self.assertEqual(self.lib.model_card_program_bytes(),programs)
        for step in (1,2):self.request(0xa2,0,1,tlv(0x71,b'increasing')+tlv(0x74,step.to_bytes(8,'big')))
        self.assertEqual(self.lib.model_card_program_bytes(),programs+160);self.assertEqual(self.lib.model_card_erase_count(),erases)
    def test_oath_password_mutual_auth_and_replay(self):
        self.select(OATH);key=b'password-key-1234';challenge=b'12345678';self.request(3,data=tlv(0x73,b'\x01'+key)+tlv(0x74,challenge)+tlv(0x75,hmac.digest(key,challenge,'sha1')));selected=dict(parse(self.select(OATH)));self.request(0xa1,expected=0x6982);data=tlv(0x75,hmac.digest(key,selected[0x74],'sha1'))+tlv(0x74,challenge);self.assertEqual(dict(parse(self.request(0xa3,data=data)))[0x75],hmac.digest(key,challenge,'sha1'));self.request(0xa1);self.request(0xa3,data=data,expected=0x6984)
    def test_oath_touch_list_rename_delete_and_calculate_all(self):
        self.select(OATH);self.request(1,data=tlv(0x71,b'old')+tlv(0x73,b'\x21\x06'+b'12345678901234567890')+b'\x78\x02');self.assertEqual(parse(self.request(0xa1)),[(0x72,b'\x21old')]);self.request(5,data=tlv(0x71,b'old')+tlv(0x71,b'new'));self.lib.model_card_presence(0);self.request(0xa2,0,1,tlv(0x71,b'new')+tlv(0x74,bytes(8)),expected=0x6985);self.assertEqual(parse(self.request(0xa4,0,1,tlv(0x74,bytes(8)))),[(0x71,b'new'),(0x7c,b'\x06')]);self.lib.model_card_presence(1);self.request(2,data=tlv(0x71,b'new'));self.assertEqual(self.request(0xa1),b'')
    def test_oath_backup_requires_authorization_and_touch_and_preserves_counter(self):
        self.select(OATH);name=b'counter';key=b'01234567890123456789';counter=2**40+9;record=bytes([len(name),len(key),0x12,8,2])+counter.to_bytes(8,'big')+bytes(8)+name+key
        self.request(7,data=record);self.request(7,data=record,expected=0x6985);self.request(7,data=record[:-1],expected=0x6a80);self.request(6,data=b'\x02',expected=0x6a80)
        self.lib.model_card_presence(0);self.assertEqual(self.request(6,data=b'\0',expected=0x6985),b'');self.assertEqual(self.request(6,data=b'\1'),b'');self.lib.model_card_presence(1)
        self.assertEqual(parse(self.request(6,data=b'\0')),[(0x71,record)]);self.assertEqual(self.lib.model_card_presence_hold(),25);self.request(0xa2,0,1,tlv(0x71,name));updated=bytearray(record);updated[5:13]=(counter+1).to_bytes(8,'big');self.assertEqual(parse(self.request(6,data=b'\0')),[(0x71,bytes(updated))])
        password_key=b'password-key-1234';challenge=b'12345678';self.request(3,data=tlv(0x73,b'\x01'+password_key)+tlv(0x74,challenge)+tlv(0x75,hmac.digest(password_key,challenge,'sha1')));selected=dict(parse(self.select(OATH)));self.request(6,data=b'\0',expected=0x6982);self.request(7,data=record,expected=0x6982)
        self.request(0xa3,data=tlv(0x75,hmac.digest(password_key,selected[0x74],'sha1'))+tlv(0x74,challenge));self.assertEqual(parse(self.request(6,data=b'\0')),[(0x71,bytes(updated))])
    def test_oath_backup_full_pages_with_maximum_record_lengths(self):
        self.select(OATH);records=[]
        for i in range(64):
            name=f'{i:02d}'.encode()+b'a'*62;key=bytes([i])*128;record=bytes([64,128,0x23,8,3])+bytes(16)+name+key;self.request(7,data=record);records.append(record)
        for page in range(2):self.assertEqual(parse(self.request(6,data=bytes([page]))),[(0x71,v) for v in records[page*32:(page+1)*32]])
        self.lib.model_card_presence(0);self.assertEqual(self.request(6,data=b'\1',expected=0x6985),b'')
    def test_first_boot_encrypted_blank_flash_is_erased_before_publication(self):
        self.lib.model_card_encrypted_blank();self.assertEqual(self.lib.object_flash_write(0,bytes(16),16),0);self.assertEqual(self.lib.objects_init(),1);self.assertEqual(self.lib.object_put(0x03001000,b'first',5),1);self.lib.model_card_reboot();self.assertEqual(self.lib.objects_init(),1);self.assertEqual(self.object_read(0x03001000),(1,b'first'))
    def test_object_store_ciphertext_integrity_and_application_reset_isolation(self):
        self.assertEqual(self.lib.objects_init(),1);value=b'PRIVATE'*50;self.assertEqual(self.lib.object_put(0x01001001,value,len(value)),1);self.assertEqual(self.lib.object_put(0x03001001,b'other',5),1);raw=ctypes.create_string_buffer(262144);self.lib.model_card_flash(raw);self.assertNotIn(value,raw.raw);self.assertEqual(self.lib.object_clear(1),1);self.assertEqual(self.object_read(0x01001001)[0],0);self.assertEqual(self.object_read(0x03001001),(1,b'other'));self.lib.model_card_reboot();self.assertEqual(self.lib.objects_init(),1);self.assertEqual(self.object_read(0x03001001),(1,b'other'))
    def test_object_publication_power_cuts_preserve_old_or_new_value(self):
        self.assertEqual(self.lib.objects_init(),1);self.assertEqual(self.lib.object_put(0x03001000,b'old',3),1);self.lib.model_card_snapshot()
        for cut in range(12):
            self.lib.model_card_restore();self.assertEqual(self.lib.objects_init(),1);self.lib.model_card_cut(cut);self.lib.object_put(0x03001000,b'new'*20,60);self.lib.model_card_reboot();self.assertEqual(self.lib.objects_init(),1);self.assertIn(self.object_read(0x03001000),( (1,b'old'),(1,b'new'*20)))
    def test_malformed_apdus_and_tlv_do_not_overwrite_outputs(self):
        self.select(PGP)
        for length in range(64):
            data=bytes((i*37+length)&255 for i in range(length));out=ctypes.create_string_buffer(b'\xa5'*8400);n=self.lib.smartcard_request(data,len(data),out);self.assertGreaterEqual(n,2);self.assertLessEqual(n,8194);self.assertEqual(out.raw[8194:8300],b'\xa5'*106)
    def test_object_authenticated_record_corruption_fails_closed(self):
        self.assertEqual(self.lib.objects_init(),1);self.assertEqual(self.lib.object_put(0x03001000,b'private state',13),1);self.lib.model_card_corrupt(160);self.assertEqual(self.object_read(0x03001000)[0],-1);self.lib.model_card_reboot();self.assertEqual(self.lib.objects_init(),0)
    def test_object_compaction_retains_live_values_after_reboot(self):
        self.assertEqual(self.lib.objects_init(),1)
        for i in range(40):self.assertEqual(self.lib.object_put(0x03001000+i,bytes([i])*1024,1024),1)
        for i in range(140):self.assertEqual(self.lib.object_put(0x03001000,bytes([i])*1024,1024),1)
        self.lib.model_card_reboot();self.assertEqual(self.lib.objects_init(),1)
        for i in range(40):self.assertEqual(self.object_read(0x03001000+i),(1,bytes([139 if i==0 else i])*1024))
    def test_atomic_application_reset_power_cuts_preserve_other_namespace(self):
        self.assertEqual(self.lib.objects_init(),1)
        for key,value in ((0x01001000,b'one'),(0x01001001,b'two'),(0x03001000,b'other')):self.assertEqual(self.lib.object_put(key,value,len(value)),1)
        self.lib.model_card_snapshot()
        for cut in range(60):
            self.lib.model_card_restore();self.assertEqual(self.lib.objects_init(),1);self.lib.model_card_cut(cut);self.lib.object_clear(1);self.lib.model_card_reboot();self.assertEqual(self.lib.objects_init(),1);a=self.object_read(0x01001000);b=self.object_read(0x01001001);self.assertIn((a,b),(((1,b'one'),(1,b'two')),((0,b''),(0,b''))));self.assertEqual(self.object_read(0x03001000),(1,b'other'))
    def test_write_failure_drops_application_authorization(self):
        self.select(PGP);self.verify(0x83,b'12345678');self.lib.model_card_cut(0);self.request(0xda,0,0x5b,b'name',expected=0x6a84);self.lib.model_card_cut(-1);self.request(0xda,0,0x5b,b'name',expected=0x6999);self.select(PGP);self.request(0xda,0,0x5b,b'name',expected=0x6982)
    def test_ccid_routes_application_chaining_and_large_get_response(self):
        def send(payload,power=False):
            packet=bytes([0x62 if power else 0x6f])+struct.pack('<I',len(payload))+bytes([0,3,0,0,0])+payload
            for at in range(0,len(packet),64):self.lib.ccid_receive(packet[at:at+64],len(packet[at:at+64]))
            self.lib.ccid_poll();out=ctypes.create_string_buffer(8300);n=self.lib.model_card_packet(out);return out.raw[10:n]
        send(b'',True);self.assertEqual(send(b'\0\xa4\x04\0'+bytes([len(PGP)])+PGP),b'\x90\0');self.assertEqual(send(b'\0\x20\0\x83\x0812345678'),b'\x90\0');data=b'certificate'*350
        for at in range(0,len(data),200):
            piece=data[at:at+200];cla=0x10 if at+len(piece)<len(data) else 0;self.assertEqual(send(bytes([cla,0xda,0x7f,0x21,len(piece)])+piece),b'\x90\0')
        reply=send(bytes.fromhex('00ca7f2120'));result=reply[:-2]
        while reply[-2]==0x61:reply=send(bytes.fromhex('00c0000000'));result+=reply[:-2]
        self.assertEqual(reply[-2:],b'\x90\0');self.assertEqual(result,data)
    def test_oath_calculate_all_full_hashes_cannot_overflow_response(self):
        self.select(OATH)
        for i in range(64):self.request(1,data=tlv(0x71,i.to_bytes(2,'big')+b'N'*62)+tlv(0x73,b'\x23\x08'+b'K'*64))
        packet=b'\x00\xa4\x00\x00\x0a'+tlv(0x74,(123).to_bytes(8,'big'));out=ctypes.create_string_buffer(b'G'*8400,8400);n=self.lib.smartcard_request(packet,len(packet),out);self.assertEqual((n,out.raw[:n]),(2,b'\x6a\x84'));self.assertEqual(out.raw[8194:],b'G'*(8400-8194));self.assertEqual(len(self.request(0xa4,0,1,tlv(0x74,(123).to_bytes(8,'big')))),64*73)
    def test_oath_full_slot_range_and_overflow_rejection(self):
        self.select(OATH)
        for i in range(64):self.request(1,data=tlv(0x71,str(i).encode())+tlv(0x73,b'\x21\x06secret'))
        self.assertEqual(len(parse(self.request(0xa1))),64);self.request(1,data=tlv(0x71,b'overflow')+tlv(0x73,b'\x21\x06secret'),expected=0x6a84);self.lib.model_card_reboot();self.select(OATH);self.assertEqual(len(parse(self.request(0xa4,0,1,tlv(0x74,(1).to_bytes(8,'big'))))),128)
    def test_openpgp_attestation_and_replaceable_issuer(self):
        self.select(PGP);self.verify(0x83,b'12345678');self.request(0xda,0,0xc1,bytes.fromhex('132a8648ce3d030107'));public=self.request(0x47,0x80,0,b'\xb6\0');self.request(0xfb,1,cla=0x80);root=x509.load_der_x509_certificate(self.request(0xca,0,0xfc));self.request(0xa5,2,4,tlv(0x60,tlv(0x5c,b'\x7f\x21')));cert=x509.load_der_x509_certificate(self.request(0xca,0x7f,0x21));root.public_key().verify(cert.signature,cert.tbs_certificate_bytes,ec.ECDSA(hashes.SHA256()));self.assertEqual(cert.public_key().public_bytes(serialization.Encoding.X962,serialization.PublicFormat.UncompressedPoint),dict(parse(dict(parse(public))[0x7f49]))[0x86]);self.request(0x47,0x80,0,bytes.fromhex('b603840181'));self.request(0xca,0,0xfc,expected=0x6a88);self.request(0xfb,1,cla=0x80);newroot=x509.load_der_x509_certificate(self.request(0xca,0,0xfc));self.assertNotEqual(root.public_key().public_numbers(),newroot.public_key().public_numbers())
    def test_openpgp_retry_configuration_is_atomic_and_resets_defaults(self):
        self.select(PGP);self.verify(0x83,b'12345678');self.request(0xf2,data=bytes([8,10,12]));self.assertEqual(self.request(0xca,0,0xc4)[-3:],bytes([8,0,12]));self.request(0x20,0,0x81,b'wrong1',expected=0x63c7);self.verify(0x83,b'12345678');self.request(0xda,0,0xd3,b'resetcode');self.assertEqual(self.request(0xca,0,0xc4)[-3:],bytes([7,10,12]))
    def test_piv_curve25519_and_p384_key_operations(self):
        self.select(PIV);self.mgmt()
        for algorithm,slot in ((0xe0,0x9c),(0xe1,0x9d),(0x14,0x82)):
            public=dict(parse(dict(parse(self.generate_piv(slot,algorithm)))[0x7f49]))[0x86];self.verify(0x80,b'123456\xff\xff')
            if algorithm==0xe1:
                peer=x25519.X25519PrivateKey.generate();reply=self.request(0x87,algorithm,slot,tlv(0x7c,tlv(0x82,b'')+tlv(0x85,peer.public_key().public_bytes_raw())));self.assertEqual(dict(parse(dict(parse(reply))[0x7c]))[0x82],peer.exchange(x25519.X25519PublicKey.from_public_bytes(public)))
            else:
                message=b'Ed25519' if algorithm==0xe0 else hashlib.sha384(b'P384').digest();reply=self.request(0x87,algorithm,slot,tlv(0x7c,tlv(0x82,b'')+tlv(0x81,message)));signature=dict(parse(dict(parse(reply))[0x7c]))[0x82]
                if algorithm==0xe0:ed25519.Ed25519PublicKey.from_public_bytes(public).verify(signature,message)
                else:ec.EllipticCurvePublicKey.from_encoded_point(ec.SECP384R1(),public).verify(signature,message,ec.ECDSA(utils.Prehashed(hashes.SHA384())))
    def test_multi_object_publication_power_cuts_are_atomic(self):
        class Change(ctypes.Structure):_fields_=[('id',ctypes.c_uint32),('value',ctypes.c_void_p),('size',ctypes.c_uint)]
        self.assertEqual(self.lib.objects_init(),1);self.assertEqual(self.lib.object_put(0x02001000,b'old-a',5),1);self.assertEqual(self.lib.object_put(0x02001001,b'old-b',5),1);self.lib.model_card_snapshot();a=ctypes.create_string_buffer(b'new-a');b=ctypes.create_string_buffer(b'new-b');changes=(Change*2)(Change(0x02001000,ctypes.cast(a,ctypes.c_void_p),5),Change(0x02001001,ctypes.cast(b,ctypes.c_void_p),5))
        for cut in range(65):
            self.lib.model_card_restore();self.assertEqual(self.lib.objects_init(),1);self.lib.model_card_cut(cut);self.lib.object_update(changes,2);self.lib.model_card_reboot();self.assertEqual(self.lib.objects_init(),1);self.assertIn((self.object_read(0x02001000),self.object_read(0x02001001)),(((1,b'old-a'),(1,b'old-b')),((1,b'new-a'),(1,b'new-b'))))
