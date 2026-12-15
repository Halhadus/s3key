# SPDX-License-Identifier: GPL-3.0-or-later
import ctypes,hashlib,hmac,unittest
import test_smartcard as card
from build_service import build
class ApplicationStatusTests(unittest.TestCase):
    request=card.SmartCardTests.request
    select=card.SmartCardTests.select
    verify=card.SmartCardTests.verify
    @classmethod
    def setUpClass(cls):cls.lib=ctypes.CDLL(str(build()))
    def setUp(self):self.lib.model_card_blank();self.lib.model_vault_blank()
    def states(self):
        value=self.lib.application_security_state();return [(value>>(2*i))&3 for i in range(7)]
    def test_blank_status_is_read_only_and_reports_defaults_and_unset_passwords(self):
        before=self.lib.model_card_program_bytes(),self.lib.model_card_erase_count()
        self.assertEqual(self.states(),[1]*7);self.assertEqual(self.states(),[1]*7)
        self.assertEqual(before,(self.lib.model_card_program_bytes(),self.lib.model_card_erase_count()))
    def test_pin_status_persists_and_reads_preserve_authentication_and_retries(self):
        self.select(card.PGP);self.request(0x24,0,0x81,b'123456new-user-pin');self.assertEqual(self.states()[:2],[2,1]);self.lib.model_card_reboot();self.select(card.PGP)
        self.verify(0x82,b'new-user-pin');before=self.request(0xca,0,0xc4);writes=self.lib.model_card_program_bytes()
        self.assertEqual(self.states()[:2],[2,1]);self.assertEqual(self.request(0xca,0,0xc4),before);self.assertEqual(self.lib.model_card_program_bytes(),writes)
        self.request(0xda,1,3,b'private data');self.assertEqual(self.request(0xca,1,3),b'private data')
    def test_oath_password_status_tracks_set_and_remove_without_authentication_attempts(self):
        self.select(card.OATH);key=b'k'*16;challenge=b'12345678'
        self.request(3,data=card.tlv(0x73,b'\x01'+key)+card.tlv(0x74,challenge)+card.tlv(0x75,hmac.new(key,challenge,hashlib.sha1).digest()))
        writes=self.lib.model_card_program_bytes();self.assertEqual(self.states()[5],2);self.assertEqual(self.lib.model_card_program_bytes(),writes)
        self.request(3,data=card.tlv(0x73,b''));self.assertEqual(self.states()[5],1)
    def test_user_pin_equal_to_admin_default_is_still_changed(self):
        self.select(card.PGP);self.request(0x24,0,0x81,b'12345612345678');self.assertEqual(self.states()[:2],[2,1])
    def test_unknown_pin_metadata_is_not_reported_as_changed(self):
        self.select(card.PGP);size=ctypes.c_uint();pin=ctypes.create_string_buffer(52);self.lib.object_get.argtypes=[ctypes.c_uint32,ctypes.c_void_p,ctypes.c_uint,ctypes.POINTER(ctypes.c_uint)];self.lib.object_put.argtypes=[ctypes.c_uint32,ctypes.c_void_p,ctypes.c_uint]
        self.assertEqual(self.lib.object_get(0x01000081,pin,52,ctypes.byref(size)),1);pin[51]=b'\x00';self.assertEqual(self.lib.object_put(0x01000081,pin,52),1);self.assertEqual(self.states()[0],0)
if __name__=='__main__':unittest.main()
