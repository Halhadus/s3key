# SPDX-License-Identifier: GPL-3.0-or-later
import ctypes,hashlib,struct,sys,unittest
from pathlib import Path
from cryptography.hazmat.primitives.asymmetric import ec
from cryptography.exceptions import InvalidSignature
from build_host import build,ROOT
import support as t
import test_protocols as v
sys.path.insert(0,str(ROOT/'tools'))
from update import bundle,validate

class S3KeyTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):cls.lib=ctypes.CDLL(str(build()))
    def setUp(self):t.LIB=self.lib;self.lib.host_init();self.lib.host_presence(1)
    def test_presence_failure_does_not_create_credential_or_signature(self):
        self.lib.host_presence(0);r=t.ctap(1,{1:bytes(32),2:{'id':'presence.invalid'},3:{'id':b'u'},4:[{'type':'public-key','alg':-7}],7:{'rk':True}});self.assertEqual(r,b'\x2f');self.assertEqual(self.lib.credential_count(),0)
        self.lib.host_presence(1);cid,_,_=v.registration(rk=True);self.lib.host_presence(0);self.assertEqual(v.assertion(cid)[0],b'\x2f');self.assertEqual(t.ctap(11),b'\x2f');self.assertEqual(t.ctap(7),b'\x2f');self.assertEqual(self.lib.credential_count(),1)
    def test_up_false_does_not_request_a_button(self):
        cid,_,_=v.registration();self.lib.host_presence(0);r=t.decoded(t.ctap(2,{1:'example.com',2:bytes(32),3:[{'type':'public-key','id':cid}],5:{'up':False}}));self.assertFalse(r[2][32]&1);self.assertEqual(self.lib.host_presence_calls(),0)
    def test_1024_resident_unique_rps_survive_reboot_and_management(self):
        saved=[]
        for i in range(1024):
            cid,_,_=v.registration(uid=i.to_bytes(2,'big'),rp='capacity-%04d.invalid'%i,rk=True)
            if i in (0,255,256,511,512,1023):saved.append((cid,'capacity-%04d.invalid'%i))
        self.assertEqual(self.lib.credential_count(),1024);self.lib.host_reboot();self.assertTrue(self.lib.host_storage_ok());self.assertEqual(self.lib.credential_count(),1024)
        for cid,rp in saved:t.decoded(v.assertion(cid,rp=rp)[0])
        r=t.ctap(1,{1:bytes(32),2:{'id':'overflow.invalid'},3:{'id':b'u'},4:[{'type':'public-key','alg':-7}],7:{'rk':True}});self.assertEqual(r,b'\x28')
        v.setpin();token=v.token(permissions=4,rp=None);first=t.decoded(v.management(token,2));self.assertEqual(first[5],1024)
        for i in range(1023):last=t.decoded(v.management(token,3))
        self.assertEqual(last[3]['id'],'capacity-1023.invalid')
    def test_large_blob_32768_fragmentation_reboot(self):
        import cbor2
        content=cbor2.dumps([{'data':b'x'*32742}]);blob=content+hashlib.sha256(content).digest()[:16];self.assertEqual(len(blob),32768)
        for at in range(0,len(blob),961):t.decoded(t.ctap(12,{2:blob[at:at+961],3:at,**({4:len(blob)} if at==0 else {})}))
        self.lib.host_reboot();actual=b''.join(t.decoded(t.ctap(12,{1:961,3:at}))[1] for at in range(0,len(blob),961));self.assertEqual(actual,blob)
    def test_update_authorization_detects_tamper_and_wrong_owner(self):
        key=ec.generate_private_key(ec.SECP256R1());data=bundle(bytes(range(256))*32,key,0x100);self.assertEqual(validate(data,key.public_key()),data)
        for offset in (0,4,8,12,16,47,48,79,80,111,112,len(data)-1):
            bad=bytearray(data);bad[offset]^=1
            with self.assertRaises((ValueError,InvalidSignature)):validate(bytes(bad),key.public_key())
        with self.assertRaises(InvalidSignature):validate(data,ec.generate_private_key(ec.SECP256R1()).public_key())
    def test_counter_persistence_and_bank_publication(self):
        cid,_,_=v.registration();first=t.decoded(v.assertion(cid)[0]);self.lib.host_reboot();second=t.decoded(v.assertion(cid)[0]);self.assertGreater(int.from_bytes(second[2][33:37],'big'),int.from_bytes(first[2][33:37],'big'))

    def test_gc_preserves_wide_rp_indices_and_reboot_state(self):
        saved=[]
        for i in range(300):
            cid,_,_=v.registration(uid=i.to_bytes(2,'big'),rp='gc-%03d.invalid'%i,rk=True)
            if i in (0,255,256,299):saved.append((cid,'gc-%03d.invalid'%i))
        for i in range(5000):self.lib.host_set_counter(i*64);self.assertEqual(self.lib.storage_commit(),1)
        self.lib.host_reboot();self.assertTrue(self.lib.host_storage_ok());self.assertEqual(self.lib.credential_count(),300)
        for cid,rp in saved:t.decoded(v.assertion(cid,rp=rp)[0])
        self.assertGreater(sum(self.lib.host_erase_count(i) for i in range(0x2a0000//4096,0x3b0000//4096)),272)

    def test_fido_reset_and_blob_writes_preserve_object_partition(self):
        import cbor2
        sentinel=bytes(range(256))*1024;self.lib.host_load(0x3c0000,sentinel,len(sentinel));v.registration(rk=True);content=cbor2.dumps([{'data':b'x'*4096}]);blob=content+hashlib.sha256(content).digest()[:16]
        for at in range(0,len(blob),961):t.decoded(t.ctap(12,{2:blob[at:at+961],3:at,**({4:len(blob)} if at==0 else {})}))
        self.lib.host_reboot();out=ctypes.create_string_buffer(len(sentinel));self.assertEqual(self.lib.host_raw_read(0x3c0000,out,len(sentinel)),1);self.assertEqual(out.raw,sentinel)
        self.assertEqual(self.lib.flash_read_safe(0x3c0000,out,16),0);self.assertEqual(self.lib.flash_write_safe(0x3c0000,b'\0'*16,16),0);self.assertEqual(self.lib.flash_erase_safe(0x3c0000),0);self.assertEqual(self.lib.storage_reset(),1);self.lib.host_reboot();self.assertEqual(self.lib.host_raw_read(0x3c0000,out,len(sentinel)),1);self.assertEqual(out.raw,sentinel)

    def test_release_descriptor_matches_cmake_and_numeric_version(self):
        import re
        from verify_build import verify_release
        current=re.search(r'#define VERSION "([^"]+)"',(ROOT/'firmware/release.h').read_text())[1];data=bytearray(128);data[48:80]=current.encode().ljust(32,b'\0');verify_release(data)
        for value in (b'255.255.255',b'X'*32):
            data[48:80]=value.ljust(32,b'\0')
            with self.assertRaises(RuntimeError):verify_release(data)
