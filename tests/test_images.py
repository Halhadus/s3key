# SPDX-License-Identifier: GPL-3.0-or-later
import ctypes,hashlib,json,struct,subprocess,unittest,zlib
from cryptography.hazmat.primitives import hashes
from cryptography.hazmat.primitives.asymmetric import rsa,padding,utils
from target import HARDWARE_INCLUDES
from config import ROOT,BUILD,workspace_init
class ImageTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        workspace_init();out=BUILD/'host';out.mkdir(exist_ok=True);lib=out/'libimages.so';includes=['tests/stubs/platform','source',*HARDWARE_INCLUDES];subprocess.run(['cc','-std=gnu17','-O1','-shared','-fPIC','-Wl,-Bsymbolic','-Wno-deprecated-declarations','-Wno-misleading-indentation','-fsanitize=undefined',*['-I'+str(ROOT/p) for p in includes],str(ROOT/'source/image.c'),str(ROOT/'source/codec.c'),str(ROOT/'tests/image_model.c'),'-lcrypto','-o',str(lib)],check=True);cls.lib=ctypes.CDLL(str(lib));P=ctypes.c_void_p
        for name in ('image_running','image_next'):getattr(cls.lib,name).restype=P
        cls.lib.image_begin.argtypes=[P,ctypes.c_size_t,P];cls.lib.image_write.argtypes=[ctypes.c_uint,P,ctypes.c_size_t];cls.lib.image_verify.argtypes=[P,ctypes.c_size_t];cls.lib.image_state.argtypes=[P,P];cls.lib.image_select.argtypes=[P];cls.lib.image_description.argtypes=[P,P];cls.key=rsa.generate_private_key(public_exponent=65537,key_size=3072)
    def setUp(self):self.lib.model_image_reset()
    def image(self,extra_padding=0):
        header=bytearray(24);header[0]=0xe9;header[1]=2;header[12]=9;header[23]=1;struct.pack_into('<I',header,4,0x40378000);desc=bytearray(256);struct.pack_into('<I',desc,0,0xabcd5432);desc[16:21]=b'2.0.0';desc[48:53]=b's3key';text=bytes(range(16));data=header+struct.pack('<II',0x3c100020,256)+desc+struct.pack('<II',0x40378000,16)+text;checksum=0xef
        for byte in desc+text:checksum^=byte
        data+=bytes(((len(data)+16)&~15)-len(data)-1)+bytes([checksum]);data+=hashlib.sha256(data).digest();data+=b'\xff'*(-len(data)%4096+extra_padding);digest=hashlib.sha256(data).digest();public=self.key.public_key().public_numbers();material=public.n.to_bytes(384,'little')+public.e.to_bytes(4,'little')+pow(2,6144,public.n).to_bytes(384,'little')+((-pow(public.n,-1,1<<32))&0xffffffff).to_bytes(4,'little');signature=self.key.sign(digest,padding.PSS(mgf=padding.MGF1(hashes.SHA256()),salt_length=32),utils.Prehashed(hashes.SHA256()))[::-1];block=b'\xe7\2\0\0'+digest+material+signature;block+=struct.pack('<I',zlib.crc32(block))+bytes(16);self.lib.model_image_trust(hashlib.sha256(material).digest());return bytes(data+block+b'\xff'*(4096-len(block)))
    def transfer(self,data):
        slot=self.lib.image_next();handle=ctypes.c_uint();self.assertEqual(self.lib.image_begin(slot,len(data),ctypes.byref(handle)),0);at=0
        for n in (1,15,17,255,4096,len(data)):
            chunk=data[at:at+n]
            if chunk:self.assertEqual(self.lib.image_write(handle.value,chunk,len(chunk)),0);at+=len(chunk)
        self.assertEqual(at,len(data));self.assertEqual(self.lib.image_finish(handle.value),0);return slot
    def test_signed_image_stream_and_descriptor(self):
        data=self.image();slot=self.transfer(data);self.assertEqual(self.lib.image_verify(slot,len(data)),1);desc=ctypes.create_string_buffer(256);self.assertEqual(self.lib.image_description(slot,desc),0);self.assertEqual(desc.raw[16:21],b'2.0.0')
    def test_image_erase_services_transport_between_sectors(self):
        handle=ctypes.c_uint();self.assertEqual(self.lib.image_begin(self.lib.image_next(),12288,ctypes.byref(handle)),0);self.assertEqual(self.lib.model_image_count(0),0);self.assertEqual(self.lib.model_image_count(2),0);self.assertEqual(self.lib.image_write(handle.value,bytes(4097),4097),0);self.assertEqual(self.lib.model_image_count(0),1);self.assertGreater(self.lib.model_image_count(2),0);self.assertEqual(self.lib.image_write(handle.value,bytes(15),15),0);self.assertEqual(self.lib.model_image_count(0),2)
    def test_installed_image_comparison_hashes_complete_image(self):
        data=self.image();slot=self.transfer(data);self.lib.image_matches.argtypes=[ctypes.c_void_p,ctypes.c_size_t,ctypes.c_void_p];self.assertEqual(self.lib.image_matches(slot,len(data),hashlib.sha256(data).digest()),1);self.assertEqual(self.lib.image_matches(slot,len(data),hashlib.sha256(data[:-1]+b'X').digest()),0)
    def test_image_verification_services_transport(self):
        data=self.image();slot=self.transfer(data);before=self.lib.model_image_count(2);self.assertEqual(self.lib.image_verify(slot,len(data)),1);self.assertGreaterEqual(self.lib.model_image_count(2)-before,(len(data)-4096)//256)
    def test_ab_selection_and_confirmation(self):
        for address in (0x20000,0xa0000):
            self.lib.model_image_reset();self.lib.model_image_running(address);slot=self.transfer(self.image());self.assertEqual(self.lib.image_select(slot),0);target=0xa0000 if address==0x20000 else 0x20000;self.lib.model_image_running(target);state=ctypes.c_uint();self.assertEqual(self.lib.image_state(self.lib.image_running(),ctypes.byref(state)),0);self.assertEqual(state.value,0);self.assertEqual(self.lib.image_confirm(),0);self.assertEqual(self.lib.image_state(self.lib.image_running(),ctypes.byref(state)),0);self.assertEqual(state.value,2)
    def test_abort_leaves_selection_unchanged(self):
        handle=ctypes.c_uint();self.assertEqual(self.lib.image_begin(self.lib.image_next(),8192,ctypes.byref(handle)),0);self.assertEqual(self.lib.image_write(handle.value,bytes(17),17),0);self.assertEqual(self.lib.image_abort(handle.value),0);state=ctypes.c_uint();self.assertEqual(self.lib.image_state(self.lib.image_running(),ctypes.byref(state)),0);self.assertEqual(state.value,2)
    def test_failed_finish_releases_transfer_for_retry(self):
        handle=ctypes.c_uint();self.assertEqual(self.lib.image_begin(self.lib.image_next(),8192,ctypes.byref(handle)),0);self.assertEqual(self.lib.image_write(handle.value,bytes(17),17),0);self.assertEqual(self.lib.image_finish(handle.value),-1);self.transfer(self.image())
    def test_missing_running_image_rejects_null_destination(self):
        self.lib.model_image_running(0);handle=ctypes.c_uint();self.assertFalse(self.lib.image_next());self.assertEqual(self.lib.image_begin(None,8192,ctypes.byref(handle)),-1)
    def test_pending_running_slot_preserves_rollback_slot(self):
        self.lib.model_image_record(0,1,2);self.lib.model_image_record(1,2,1);self.lib.model_image_running(0xa0000);before=self.lib.model_image_count(0);handle=ctypes.c_uint();self.assertEqual(self.lib.image_begin(self.lib.image_next(),8192,ctypes.byref(handle)),-1);self.assertEqual(self.lib.model_image_count(0),before)
    def test_selected_new_slot_cannot_be_erased_before_restart(self):
        self.lib.model_image_record(0,1,2);self.lib.model_image_record(1,2,0);before=self.lib.model_image_count(0);handle=ctypes.c_uint();self.assertEqual(self.lib.image_begin(self.lib.image_next(),8192,ctypes.byref(handle)),-1);self.assertEqual(self.lib.model_image_count(0),before)
    def test_invalid_image_length_rejected_before_erase(self):
        handle=ctypes.c_uint()
        for length in (4096,8193):self.assertEqual(self.lib.image_begin(self.lib.image_next(),length,ctypes.byref(handle)),-1)
        self.assertEqual(self.lib.model_image_count(0),0)
    def test_noncanonical_signed_padding_is_rejected(self):
        data=self.image(extra_padding=4096);handle=ctypes.c_uint();self.assertEqual(self.lib.image_begin(self.lib.image_next(),len(data),ctypes.byref(handle)),0);self.assertEqual(self.lib.image_write(handle.value,data,len(data)),0);self.assertEqual(self.lib.image_finish(handle.value),-1)
    def test_state_is_for_requested_slot_not_other_selected_slot(self):
        self.lib.model_image_record(0,1,2);self.lib.model_image_record(1,2,0);state=ctypes.c_uint();self.assertEqual(self.lib.image_state(self.lib.image_running(),ctypes.byref(state)),0);self.assertEqual(state.value,2)
    def test_newer_rejection_is_not_hidden_by_older_valid_record(self):
        self.lib.model_image_record(0,1,2);self.lib.model_image_record(1,3,4);state=ctypes.c_uint();self.assertEqual(self.lib.image_state(self.lib.image_running(),ctypes.byref(state)),-1)
