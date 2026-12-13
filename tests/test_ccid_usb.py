# SPDX-License-Identifier: GPL-3.0-or-later
import ctypes,subprocess,unittest
from build_host import ROOT
from config import BUILD
class CcidUsbTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        out=BUILD/'host/libccid-usb.so';subprocess.run(['cc','-std=c11','-fsanitize=undefined','-shared','-fPIC','-I'+str(ROOT/'tests/stubs/usb'),'-I'+str(ROOT/'source'),str(ROOT/'tests/ccid_usb_model.c'),str(ROOT/'source/codec.c'),'-o',str(out)],check=True);cls.lib=ctypes.CDLL(str(out))
    def test_plaintext_response_retained_until_completion_then_wiped(self):
        self.lib.model_usb_open();secret=b'decrypted application plaintext';self.assertEqual(self.lib.ccid_send(secret,len(secret)),1);out=ctypes.create_string_buffer(8300);n=self.lib.model_usb_buffer(out);self.assertEqual(out.raw[:len(secret)],secret);self.lib.model_usb_complete();self.lib.model_usb_buffer(out);self.assertEqual(out.raw[:n],bytes(n))
    def test_usb_reset_wipes_pending_response_and_receive_buffer(self):
        self.lib.model_usb_open();self.lib.ccid_send(b'private',7);self.lib.model_usb_reset();out=ctypes.create_string_buffer(8300);n=self.lib.model_usb_buffer(out);self.assertEqual(out.raw[:n],bytes(n));self.assertEqual(self.lib.model_usb_receive(b'private',7,out),7);self.assertEqual(out.raw[:7],b'private')
    def test_failed_transfer_start_wipes_unsubmitted_response(self):
        self.lib.model_usb_open();self.lib.model_usb_write_failure();self.assertEqual(self.lib.ccid_send(b'private',7),0);out=ctypes.create_string_buffer(8300);n=self.lib.model_usb_buffer(out);self.assertEqual(out.raw[:n],bytes(n))
    def test_initial_out_transfer_failure_does_not_open_ccid(self):
        self.assertEqual(self.lib.model_usb_configure(1),0);self.assertEqual(self.lib.ccid_send(b'data',4),0);self.assertEqual(self.lib.model_usb_configure(0),77);self.assertEqual(self.lib.ccid_send(b'data',4),1)
