# SPDX-License-Identifier: GPL-3.0-or-later
import ctypes,hashlib,unittest
import cbor2
from build_host import build
class MessageLimitTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):cls.lib=ctypes.CDLL(str(build()))
    def setUp(self):self.lib.host_init()
    def request(self,data):
        out=ctypes.create_string_buffer(b'\xa5'*4224);size=self.lib.ctap_request(data,len(data),out);self.assertLessEqual(size,4096);self.assertEqual(out.raw[4176:4224],b'\xa5'*48);return out.raw[:size]
    def registration(self,size):
        request={1:hashlib.sha256(b'message-limit').digest(),2:{'id':'example.com'},3:{'id':b'user'},4:[{'alg':-7,'type':'public-key'}],100:bytes(3000)};encoded=b'\x01'+cbor2.dumps(request,canonical=True);request[100]=bytes(3000+size-len(encoded));encoded=b'\x01'+cbor2.dumps(request,canonical=True);self.assertEqual(len(encoded),size);return encoded
    def test_get_info_reports_4096(self):self.assertEqual(cbor2.loads(self.request(b'\x04')[1:])[5],4096)
    def test_full_4096_byte_ctap_request_is_accepted(self):self.assertEqual(self.request(self.registration(4096))[0],0)
    def test_ctap_request_above_4096_is_rejected(self):self.assertEqual(self.request(self.registration(4097)),b'\x03')
