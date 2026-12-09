# SPDX-License-Identifier: GPL-3.0-or-later
import ctypes,subprocess,unittest
from config import ROOT,BUILD,workspace_init
class UsbRuntimeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        workspace_init();out=BUILD/'host';out.mkdir(exist_ok=True);target=out/'libusb_runtime.so';subprocess.run(['cc','-std=c11','-DHOST_TEST','-shared','-fPIC','-Wl,-Bsymbolic','-fsanitize=undefined','-I'+str(ROOT/'tests/usb_sdk'),'-I'+str(ROOT/'tests/sdk'),'-I'+str(ROOT/'firmware'),str(ROOT/'tests/usb_model.c'),'-o',str(target)],check=True);cls.lib=ctypes.CDLL(str(target))
    def setUp(self):self.lib.model_usb_reset();self.lib.usb_init_key()
    def test_suspend_cancels_sessions_and_resume_restores_mount(self):
        self.lib.model_usb_mount();self.assertEqual(self.lib.transport_mounted(),1);self.lib.model_usb_suspend();self.assertEqual(self.lib.transport_mounted(),0);self.assertEqual(self.lib.model_usb_value(0),0);self.assertEqual(self.lib.model_usb_value(1),1);self.assertEqual(self.lib.model_usb_value(2),2);self.lib.model_usb_resume();self.assertEqual(self.lib.transport_mounted(),1);self.assertEqual(self.lib.model_usb_value(0),1);self.assertEqual(self.lib.model_usb_value(1),0)
    def test_wait_blocks_on_usb_queue_with_rounded_rtos_timeout(self):
        for delay,expected in ((1,10),(10,10),(11,20),(5000,5000)):
            self.lib.transport_wait(delay);self.assertEqual(self.lib.model_usb_value(3),expected);self.assertEqual(self.lib.model_usb_value(4),0)
        self.lib.transport_service();self.assertEqual(self.lib.model_usb_value(3),0)
    def test_unmount_clears_configuration(self):
        self.lib.model_usb_mount();self.lib.model_usb_unmount();self.assertEqual(self.lib.transport_mounted(),0);self.assertEqual(self.lib.model_usb_value(0),0);self.assertEqual(self.lib.model_usb_value(1),1)
