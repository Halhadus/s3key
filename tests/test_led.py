# SPDX-License-Identifier: GPL-3.0-or-later
import ctypes,subprocess,unittest
from config import ROOT,BUILD,workspace_init
class LedTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        workspace_init();out=BUILD/'host';out.mkdir(exist_ok=True);target=out/'libled.so';subprocess.run(['cc','-std=c11','-DHOST_TEST','-DCONFIG_S3KEY_RGB_GPIO=21','-DCONFIG_S3KEY_RGB_GRB=0','-shared','-fPIC','-Wl,-Bsymbolic','-fsanitize=undefined','-I'+str(ROOT/'tests/stubs/platform'),'-I'+str(ROOT/'source'),str(ROOT/'tests/led_model.c'),'-o',str(target)],check=True);cls.lib=ctypes.CDLL(str(target))
    def setUp(self):self.lib.model_led_reset();self.assertEqual(self.lib.led_init(),1)
    def test_color_is_sent_only_when_it_changes(self):
        self.assertEqual(self.lib.model_led_count(0),0);self.lib.led_suspend(0);self.lib.led_poll();self.assertEqual(self.lib.model_led_count(0),1);self.assertEqual(self.lib.model_led_count(1),0x000100)
        for _ in range(10):self.lib.model_led_advance(50);self.lib.led_poll()
        self.assertEqual(self.lib.model_led_count(0),1);self.assertEqual(ctypes.c_uint(self.lib.led_next_ms()).value,0xffffffff)
    def test_suspend_turns_off_and_resume_restores_status(self):
        for state,color in ((0,0x000100),(1,0),(0,0x000100)):
            self.lib.led_suspend(state);self.lib.led_poll();self.assertEqual(self.lib.model_led_count(1),color)
    def test_idle_error_color_has_a_deadline_without_usb_traffic(self):
        self.lib.led_suspend(0);self.lib.led_poll();ctypes.c_int.in_dll(self.lib,'crypto_fault').value=1;self.assertEqual(self.lib.led_next_ms(),50);self.lib.model_led_advance(50);self.lib.led_poll();self.assertEqual(self.lib.model_led_count(1),0x080000);self.assertEqual(ctypes.c_uint(self.lib.led_next_ms()).value,0xffffffff)
    def test_failed_color_transmission_is_retried(self):
        self.lib.led_suspend(0);self.lib.model_led_failure(1);self.lib.led_poll();self.assertEqual(self.lib.model_led_count(0),1);self.assertEqual(self.lib.model_led_count(1),0)
        self.lib.model_led_failure(0);self.lib.model_led_advance(50);self.lib.led_poll();self.assertEqual(self.lib.model_led_count(0),2);self.assertEqual(self.lib.model_led_count(1),0x000100)
        self.lib.model_led_advance(50);self.lib.led_poll();self.assertEqual(self.lib.model_led_count(0),2)
