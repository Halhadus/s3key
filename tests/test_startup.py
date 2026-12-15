# SPDX-License-Identifier: GPL-3.0-or-later
import ctypes,subprocess,unittest
from build_host import ROOT
from config import BUILD
class StartupTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        output=BUILD/'host/libstartup.so';subprocess.run(['cc','-std=c11','-DHOST_TEST','-shared','-fPIC','-Wl,-Bsymbolic','-I'+str(ROOT/'tests/stubs/platform'),'-I'+str(ROOT/'source'),str(ROOT/'source/main.c'),str(ROOT/'source/codec.c'),str(ROOT/'tests/startup_model.c'),'-o',str(output)],check=True);cls.lib=ctypes.CDLL(str(output))
    def test_candidate_confirms_after_usb_initialization_and_service(self):
        self.assertEqual(self.lib.model_start(0,1),0);self.assertEqual(self.lib.startup_count(0),1);self.assertGreater(self.lib.startup_count(1),1);self.assertLess(self.lib.startup_count(1),20);self.assertEqual(self.lib.startup_count(2),1);self.assertEqual(self.lib.startup_count(3),0)
    def test_platform_crypto_usb_and_storage_failure_reject_candidate(self):
        for phase in (1,2,3,7,8,10):
            with self.subTest(phase=phase):self.lib.model_start(phase,1);self.assertEqual(self.lib.startup_count(2),0);self.assertEqual(self.lib.startup_count(3),1)
    def test_missing_usb_mount_rejects_candidate(self):
        self.lib.model_start(4,1);self.assertEqual(self.lib.startup_count(2),0);self.assertEqual(self.lib.startup_count(3),1)
    def test_confirmation_failure_enters_recovery(self):
        self.assertEqual(self.lib.model_start(5,1),7);self.assertEqual(self.lib.startup_count(2),1)
    def test_existing_valid_image_is_not_reconfirmed(self):
        self.assertEqual(self.lib.model_start(0,0),0);self.assertEqual(self.lib.startup_count(2),0);self.assertEqual(self.lib.startup_count(7),0);self.assertEqual(self.lib.startup_count(8),1)
    def test_pending_image_reports_initializing_before_first_usb_dispatch(self):
        self.assertEqual(self.lib.model_start(0,1),0);self.assertEqual(self.lib.startup_count(7),1);self.assertEqual(self.lib.startup_count(8),0)
    def test_writable_storage_is_loaded_only_after_confirmation(self):
        self.assertEqual(self.lib.model_start(0,1),0);self.assertEqual(self.lib.startup_count(4),1);self.assertEqual(self.lib.startup_count(5),1)
    def test_storage_failure_after_confirmation_enters_recovery(self):
        self.assertEqual(self.lib.model_start(9,1),6);self.assertEqual(self.lib.startup_count(2),1);self.assertEqual(self.lib.startup_count(3),0)
    def test_confirmation_requires_two_seconds_after_late_mount(self):
        self.assertEqual(self.lib.model_start(12,1),0);self.assertGreaterEqual(self.lib.startup_confirmed_at(),12000);self.assertEqual(self.lib.startup_count(2),1)
    def test_usb_remount_restarts_confirmation_interval(self):
        self.assertEqual(self.lib.model_start(13,1),0);self.assertGreaterEqual(self.lib.startup_confirmed_at(),12000);self.assertEqual(self.lib.startup_count(2),1)
    def test_mount_too_late_keeps_global_confirmation_deadline(self):
        self.lib.model_start(14,1);self.assertEqual(self.lib.startup_count(2),0);self.assertEqual(self.lib.startup_count(3),1)
    def test_unreadable_image_state_enters_recovery_without_loading_storage(self):
        self.assertEqual(self.lib.model_start(11,1),7);self.assertEqual(self.lib.startup_count(2),0);self.assertEqual(self.lib.startup_count(4),0);self.assertEqual(self.lib.startup_count(5),0)
    def test_idle_loop_services_ctap_expiration(self):
        self.lib.model_start(0,0);self.assertGreater(self.lib.startup_count(6),1);self.assertEqual(self.lib.startup_count(6),self.lib.startup_count(1))
