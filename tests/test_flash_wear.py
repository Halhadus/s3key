# SPDX-License-Identifier: GPL-3.0-or-later
import ctypes,hashlib,hmac,unittest
from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.primitives.asymmetric import ec
from cryptography.hazmat.primitives.ciphers import Cipher,algorithms,modes
from build_host import build
class FlashWearTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):cls.lib=ctypes.CDLL(str(build()));cls.lib.host_budget.argtypes=[ctypes.c_long]
    def setUp(self):self.lib.host_init();self.assertEqual(self.lib.host_storage_ok(),1)
    def counter(self):
        value=ctypes.c_uint32();self.assertEqual(self.lib.credential_counter(ctypes.byref(value)),1);return value.value
    def test_counter_reservation_persists_across_reload_not_reboot(self):
        self.assertEqual(self.counter(),1);before=self.lib.host_program_count();self.assertEqual(self.counter(),2);self.assertEqual(self.lib.storage_reload(),1);self.assertEqual(self.counter(),3);self.assertEqual(self.lib.host_program_count(),before);self.lib.host_reboot();self.assertEqual(self.counter(),65)
    def test_hot_state_record_survives_every_program_byte_cut(self):
        state=(ctypes.c_uint8*self.lib.host_state_size()).in_dll(self.lib,'state')
        for cut in range(65):
            self.lib.host_init();self.lib.host_set_counter(64);state[25]=7;before=self.lib.host_program_count();self.lib.host_budget(cut);ok=self.lib.storage_hot_commit();self.assertEqual(bool(ok),cut==64);self.lib.host_reboot();self.assertEqual(self.lib.host_storage_ok(),1);persisted=self.lib.host_counter();self.assertIn(persisted,(0,64));self.assertEqual(state[25],7 if persisted else 8);self.assertTrue(not ok or persisted==64)
            if cut:self.assertEqual(self.counter(),65 if persisted else 1)
            if ok:self.assertEqual(self.lib.host_program_count(),before+8)
    def test_erase_proof_is_not_reused_after_reboot_or_program(self):
        addr=0x120000;sector=addr//4096;self.assertEqual(self.lib.flash_erase_safe(addr),1);before=self.lib.host_erase_count(sector);self.assertEqual(self.lib.flash_erase_safe(addr),1);self.assertEqual(self.lib.host_erase_count(sector),before);self.assertEqual(self.lib.flash_write_safe(addr,b'x'*16,16),1);self.assertEqual(self.lib.flash_erase_safe(addr),1);self.assertEqual(self.lib.host_erase_count(sector),before+1);self.lib.host_reboot();self.assertEqual(self.lib.flash_erase_safe(addr),1);self.assertEqual(self.lib.host_erase_count(sector),before+2)

    def test_pin_change_commits_twice_and_invalid_new_pin_restores_retries(self):
        def request(packet):
            out=ctypes.create_string_buffer(4176);n=self.lib.ctap_request(packet,len(packet),out);return out.raw[:n]
        def agreement():
            response=request(bytes.fromhex('06a201010202'));prefix=bytes.fromhex('00a101a501020338182001215820');self.assertEqual(response[:len(prefix)],prefix);x=response[len(prefix):len(prefix)+32];self.assertEqual(response[len(prefix)+32:len(prefix)+35],bytes.fromhex('225820'));y=response[-32:];private=ec.generate_private_key(ec.SECP256R1());public=ec.EllipticCurvePublicKey.from_encoded_point(ec.SECP256R1(),b'\x04'+x+y);raw=private.public_key().public_bytes(serialization.Encoding.X962,serialization.PublicFormat.UncompressedPoint);return bytes.fromhex('a501020338182001215820')+raw[1:33]+bytes.fromhex('225820')+raw[33:],hashlib.sha256(private.exchange(ec.ECDH(),public)).digest()
        def encrypted(key,data):
            enc=Cipher(algorithms.AES(key),modes.CBC(bytes(16))).encryptor();return enc.update(data)+enc.finalize()
        def change(old,new):
            peer,key=agreement();new_enc=encrypted(key,new.ljust(64,b'\0'));old_enc=encrypted(key,hashlib.sha256(old).digest()[:16]);mac=hmac.digest(key,new_enc+old_enc,'sha256')[:16];return request(bytes.fromhex('06a60101020403')+peer+b'\x04\x50'+mac+b'\x05\x58\x40'+new_enc+b'\x06\x50'+old_enc)
        peer,key=agreement();enc=encrypted(key,b'123456'.ljust(64,b'\0'));mac=hmac.digest(key,enc,'sha256')[:16];self.assertEqual(request(bytes.fromhex('06a50101020303')+peer+b'\x04\x50'+mac+b'\x05\x58\x40'+enc),b'\0');before=self.lib.host_program_count();self.assertEqual(change(b'123456',b'1'),b'\x37');self.assertEqual(self.lib.host_program_count(),before+8);self.lib.host_reboot();state=(ctypes.c_uint8*self.lib.host_state_size()).in_dll(self.lib,'state');self.assertEqual(state[25],8);before=self.lib.host_program_count();self.assertEqual(change(b'123456',b'654321'),b'\0');self.assertEqual(self.lib.host_program_count(),before+8);self.lib.host_reboot();self.assertEqual(bytes(state[8:24]),hashlib.sha256(b'654321').digest()[:16]);self.assertEqual(state[25],8)
