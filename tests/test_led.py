# SPDX-License-Identifier: GPL-3.0-or-later
import ctypes,subprocess,unittest
from config import ROOT,BUILD,workspace_init
class LedTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        workspace_init();out=BUILD/'host';out.mkdir(exist_ok=True);target=out/'libled.so';subprocess.run(['cc','-std=c11','-DHOST_TEST','-DCONFIG_S3KEY_RGB_GPIO=21','-DCONFIG_S3KEY_RGB_GRB=0','-shared','-fPIC','-Wl,-Bsymbolic','-fsanitize=undefined','-I'+str(ROOT/'tests/power_sdk'),'-I'+str(ROOT/'tests/sdk'),'-I'+str(ROOT/'firmware'),str(ROOT/'tests/led_model.c'),'-o',str(target)],check=True);cls.lib=ctypes.CDLL(str(target))
    def setUp(self):self.lib.model_led_reset();self.assertEqual(self.lib.board_led_init(),1)
    def test_channel_is_enabled_only_for_color_changes(self):
        self.assertEqual(self.lib.model_led_count(1),0);self.lib.board_led_suspend(0);self.lib.board_led_poll();self.assertEqual(self.lib.model_led_count(0),0);self.assertEqual(self.lib.model_led_count(1),1);self.assertEqual(self.lib.model_led_count(2),1);self.assertEqual(self.lib.model_led_count(4),0x000100)
        for _ in range(10):self.lib.model_led_advance(50);self.lib.board_led_poll()
        self.assertEqual(self.lib.model_led_count(3),1);self.assertEqual(ctypes.c_uint(self.lib.board_led_next_ms()).value,0xffffffff)
    def test_suspend_turns_off_and_resume_restores_status(self):
        for state,color in ((0,0x000100),(1,0),(0,0x000100)):
            self.lib.board_led_suspend(state);self.lib.board_led_poll();self.assertEqual(self.lib.model_led_count(4),color);self.assertEqual(self.lib.model_led_count(0),0)
    def test_idle_error_color_has_a_deadline_without_usb_traffic(self):
        self.lib.board_led_suspend(0);self.lib.board_led_poll();ctypes.c_int.in_dll(self.lib,'crypto_fault').value=1;self.assertEqual(self.lib.board_led_next_ms(),50);self.lib.model_led_advance(50);self.lib.board_led_poll();self.assertEqual(self.lib.model_led_count(4),0x080000);self.assertEqual(ctypes.c_uint(self.lib.board_led_next_ms()).value,0xffffffff)
    def test_failed_transmission_or_wait_releases_channel(self):
        for failure in (1,2,3):
            with self.subTest(failure=failure):
                self.setUp();self.lib.board_led_suspend(0);self.lib.model_led_failure(failure);self.lib.board_led_poll();self.assertEqual(self.lib.model_led_count(0),0);self.assertEqual(self.lib.model_led_count(1),self.lib.model_led_count(2));self.lib.model_led_failure(0);self.lib.model_led_advance(50);self.lib.board_led_poll();self.assertEqual(self.lib.model_led_count(4),0x000100)
