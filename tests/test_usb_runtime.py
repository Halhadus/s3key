# SPDX-License-Identifier: GPL-3.0-or-later
import ctypes,subprocess,unittest
from config import ROOT,BUILD,workspace_init
class UsbRuntimeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        workspace_init();out=BUILD/'host';out.mkdir(exist_ok=True);target=out/'libusb_runtime.so';subprocess.run(['cc','-std=c11','-DHOST_TEST','-shared','-fPIC','-Wl,-Bsymbolic','-fsanitize=undefined','-I'+str(ROOT/'tests/stubs/usb'),'-I'+str(ROOT/'tests/stubs/platform'),'-I'+str(ROOT/'source'),str(ROOT/'tests/usb_model.c'),'-o',str(target)],check=True);cls.lib=ctypes.CDLL(str(target))
    def setUp(self):self.lib.model_usb_reset();self.lib.usb_app_init()
    def test_suspend_cancels_sessions_and_resume_restores_mount(self):
        self.lib.model_usb_mount();self.assertEqual(self.lib.transport_mounted(),1);self.lib.model_usb_suspend();self.assertEqual(self.lib.transport_mounted(),0);self.assertEqual(self.lib.model_usb_value(0),0);self.assertEqual(self.lib.model_usb_value(1),1);self.assertEqual(self.lib.model_usb_value(2),2);self.lib.model_usb_resume();self.assertEqual(self.lib.transport_mounted(),1);self.assertEqual(self.lib.model_usb_value(0),1);self.assertEqual(self.lib.model_usb_value(1),0)
    def test_wait_uses_hardware_timer_without_a_periodic_tick(self):
        for delay,expected in ((1,1),(10,10),(11,11),(5000,5000)):
            self.lib.transport_wait(delay);self.assertEqual(self.lib.model_usb_value(3),0);self.assertEqual(self.lib.model_usb_value(4),expected)
        self.lib.transport_service();self.assertEqual(self.lib.model_usb_value(3),0)
    def test_unmount_clears_configuration(self):
        self.lib.model_usb_mount();self.lib.model_usb_unmount();self.assertEqual(self.lib.transport_mounted(),0);self.assertEqual(self.lib.model_usb_value(0),0);self.assertEqual(self.lib.model_usb_value(1),1)

    def test_service_keeps_watchdog_fed_without_an_idle_wait(self):
        self.lib.model_usb_reset()
        for _ in range(8):self.lib.transport_service()
        self.assertEqual(self.lib.model_usb_value(5),8)
    def test_descriptor_version_and_configuration_index(self):
        self.lib.tud_descriptor_device_cb.restype=ctypes.c_void_p;self.lib.tud_descriptor_configuration_cb.restype=ctypes.c_void_p;descriptor=ctypes.string_at(self.lib.tud_descriptor_device_cb(),18);self.assertEqual(descriptor[12:14],b'\x00\x02');self.assertTrue(self.lib.tud_descriptor_configuration_cb(0));self.assertFalse(self.lib.tud_descriptor_configuration_cb(1))
    def test_idle_wakeup_does_not_create_active_work(self):
        self.lib.transport_wait(5000);self.assertEqual(self.lib.model_usb_value(6),0);self.assertEqual(self.lib.model_usb_value(7),0)
    def test_active_wait_lowers_frequency_and_restores_only_previous_work(self):
        self.lib.power_active(1);self.lib.transport_wait(10);self.assertEqual(self.lib.model_usb_value(7),0);self.assertEqual(self.lib.model_usb_value(6),1)
    def test_queued_usb_work_skips_sleep_without_changing_activity(self):
        self.lib.model_usb_pending(1);self.lib.transport_wait(5000);self.assertEqual(self.lib.model_usb_value(4),0);self.assertEqual(self.lib.model_usb_value(6),0)
