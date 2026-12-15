# SPDX-License-Identifier: GPL-3.0-or-later
import ctypes,struct,subprocess,unittest,re
from cryptography.hazmat.primitives.asymmetric import ec
from cryptography.hazmat.primitives import serialization
from build_host import ROOT
from config import BUILD
from update import bundle
CURRENT=int(re.search(r'#define FIRMWARE_VERSION (0x[0-9a-fA-F]+)',(ROOT/'source/release.h').read_text())[1],16)
class UpdaterTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        out=BUILD/'host/libupdater.so';subprocess.run(['cc','-std=c11','-DHOST_TEST','-shared','-fPIC','-Wl,-Bsymbolic','-Wno-deprecated-declarations','-I'+str(ROOT/'tests/stubs/platform'),'-I'+str(ROOT/'source'),str(ROOT/'source/codec.c'),str(ROOT/'source/update.c'),str(ROOT/'tests/update_model.c'),'-lcrypto','-o',str(out)],check=True);cls.lib=ctypes.CDLL(str(out))
    def call(self,data):
        out=ctypes.create_string_buffer(128);n=self.lib.update_request(data,len(data),out);return out.raw[:n]
    def setUp(self):
        self.call(b'\x04');self.lib.model_advance(501);self.lib.update_tick();self.call(b'\x06');self.lib.model_reset();self.key=ec.generate_private_key(ec.SECP256R1());self.lib.model_owner(self.key.public_key().public_bytes(serialization.Encoding.X962,serialization.PublicFormat.UncompressedPoint)[1:]);self.image=bytes(range(256))*32;self.data=bundle(self.image,self.key,CURRENT)
    def write(self,image=None):
        image=self.image if image is None else image
        for at in range(0,len(image),1920):self.assertEqual(self.call(b'\x02'+struct.pack('<I',at)+image[at:at+1920]),b'\0')
    def test_signature_rejection_precedes_erase(self):
        for offset in (0,4,8,12,16,48,80,111):
            bad=bytearray(self.data[:112]);bad[offset]^=1;self.assertNotEqual(self.call(b'\x01'+bad),b'\0');self.assertEqual(self.lib.model_count(0),0)
        old=bundle(self.image,self.key,1);self.lib.model_version(1);self.assertEqual(self.call(b'\x01'+old[:112]),b'\0');self.write();self.assertEqual(self.call(b'\x03'),b'\0')
    def test_complete_update_and_delayed_reboot(self):
        self.assertEqual(self.call(b'\x01'+self.data[:112]),b'\0');self.assertNotEqual(self.call(b'\x02'+struct.pack('<I',1)+b'x'),b'\0');self.assertEqual(self.lib.model_count(1),0);self.write();self.assertEqual(self.call(b'\x03'),b'\0');self.assertEqual(self.lib.model_count(4),1);self.assertEqual(self.call(b'\x04'),b'\0');self.assertEqual(self.lib.model_count(5),0);self.lib.model_advance(501);self.lib.update_tick();self.assertEqual(self.lib.model_count(5),1)
    def test_identical_image_does_not_write_select_or_reboot(self):
        self.lib.model_same_image(1);self.assertEqual(self.call(b'\x01'+self.data[:112]),b'\0');self.write();self.assertEqual(self.call(b'\x03'),b'\0');self.assertEqual(self.call(b'\x04'),b'\0');self.lib.model_advance(501);self.lib.update_tick();self.assertEqual([self.lib.model_count(i) for i in (1,2,4,5)],[0,0,0,0])
    def test_idle_wait_tracks_upload_timeout_and_restart(self):
        self.assertEqual(ctypes.c_uint(self.lib.update_next_ms()).value,0xffffffff);self.assertEqual(self.call(b'\x01'+self.data[:112]),b'\0');self.assertEqual(self.lib.update_next_ms(),30001);self.write();self.assertEqual(self.call(b'\x03'),b'\0');self.assertEqual(self.call(b'\x04'),b'\0');self.assertEqual(self.lib.update_next_ms(),500);self.lib.model_advance(499);self.assertEqual(self.lib.update_next_ms(),1);self.lib.model_advance(1);self.assertEqual(self.lib.update_next_ms(),0)
    def test_digest_and_esp_signature_failures_do_not_select_slot(self):
        self.assertEqual(self.call(b'\x01'+self.data[:112]),b'\0');self.write(bytes(len(self.image)));self.assertNotEqual(self.call(b'\x03'),b'\0');self.assertEqual(self.lib.model_count(2),0);self.assertEqual(self.lib.model_count(4),0)
        self.assertEqual(self.call(b'\x01'+self.data[:112]),b'\0');self.write();self.lib.model_fail(3);self.assertNotEqual(self.call(b'\x03'),b'\0');self.assertEqual(self.lib.model_count(4),0)
    def test_wrong_project_write_failure_and_timeout(self):
        self.assertEqual(self.call(b'\x01'+self.data[:112]),b'\0');self.write();self.lib.model_fail(4);self.assertNotEqual(self.call(b'\x03'),b'\0');self.assertEqual(self.lib.model_count(4),0)
        self.lib.model_fail(0);self.assertEqual(self.call(b'\x01'+self.data[:112]),b'\0');self.lib.model_advance(30001);self.lib.update_tick();self.assertGreater(self.lib.model_count(3),0);self.assertNotEqual(self.call(b'\x02'+bytes(4)+b'x'),b'\0')
    def test_rom_download_is_not_a_vendor_operation(self):
        self.assertNotEqual(self.call(b'\x05'),b'\0');self.lib.model_advance(1000);self.lib.update_tick();self.assertEqual(self.lib.model_count(5),0)

    def test_signed_nonzero_reserved_word_is_rejected_before_erase(self):
        from cryptography.hazmat.primitives import hashes
        from cryptography.hazmat.primitives.asymmetric import utils
        header=bytearray(self.data[:48]);struct.pack_into('<I',header,12,1);r,s=utils.decode_dss_signature(self.key.sign(bytes(header),ec.ECDSA(hashes.SHA256())));signed=bytes(header)+r.to_bytes(32,'big')+s.to_bytes(32,'big');self.assertNotEqual(self.call(b'\x01'+signed),b'\0');self.assertEqual(self.lib.model_count(0),0)
    def test_unterminated_project_descriptor_is_rejected(self):
        self.assertEqual(self.call(b'\x01'+self.data[:112]),b'\0');self.write();self.lib.model_fail(6);self.assertNotEqual(self.call(b'\x03'),b'\0');self.assertEqual(self.lib.model_count(4),0)
    def test_delayed_reboot_survives_uptime_wrap(self):
        self.assertEqual(self.call(b'\x01'+self.data[:112]),b'\0');self.write();self.assertEqual(self.call(b'\x03'),b'\0');self.lib.model_advance(ctypes.c_uint(0xfffffe0c));self.assertEqual(self.call(b'\x04'),b'\0');self.lib.model_advance(499);self.lib.update_tick();self.assertEqual(self.lib.model_count(5),0);self.lib.model_advance(1);self.lib.update_tick();self.assertEqual(self.lib.model_count(5),1)
    def test_overflowing_descriptor_version_is_rejected(self):
        self.assertEqual(self.call(b'\x01'+self.data[:112]),b'\0');self.write();self.lib.model_fail(7);self.assertNotEqual(self.call(b'\x03'),b'\0');self.assertEqual(self.lib.model_count(4),0)
    def test_finalized_update_cannot_be_aborted_or_overwritten(self):
        self.assertEqual(self.call(b'\x01'+self.data[:112]),b'\0');self.write();self.assertEqual(self.call(b'\x03'),b'\0');self.assertNotEqual(self.call(b'\x06'),b'\0');self.assertNotEqual(self.call(b'\x01'+self.data[:112]),b'\0');self.assertEqual(self.lib.model_count(0),1);self.assertEqual(self.call(b'\x04'),b'\0');self.lib.model_advance(400);self.assertEqual(self.call(b'\x04'),b'\0');self.lib.model_advance(100);self.lib.update_tick();self.assertEqual(self.lib.model_count(5),1)
