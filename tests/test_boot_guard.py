# SPDX-License-Identifier: GPL-3.0-or-later
import ctypes,subprocess,unittest
from build_host import ROOT
from config import BUILD
class BootGuardTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        output=BUILD/'host/libbootguard.so';output.parent.mkdir(parents=True,exist_ok=True);subprocess.run(['cc','-DHOST_TEST','-std=c11','-shared','-fPIC','-Wl,-Bsymbolic','-I'+str(ROOT/'tests/stubs/platform'),'-I'+str(ROOT/'source'),str(ROOT/'source/bootloader/guard.c'),str(ROOT/'tests/boot_guard_model.c'),'-o',str(output)],check=True);cls.lib=ctypes.CDLL(str(output))
    def test_missing_purpose_or_protection_stops_before_security_transition(self):
        for block in range(4):
            for check in range(1,5):
                with self.subTest(block=block,check=check):self.lib.model_guard(block,check);self.assertEqual(self.lib.guard_resets(),1);self.assertEqual(self.lib.guard_writes(),0)
    def test_prepared_protected_roots_allow_bootloader_to_continue(self):
        self.lib.model_guard(0,0);self.assertEqual(self.lib.guard_resets(),0);self.assertEqual(self.lib.guard_writes(),2)

    def test_usb_download_lock_failure_stops_boot(self):
        for field in (1,2):
            self.lib.model_guard_failure(field);self.assertEqual(self.lib.guard_resets(),1);self.assertEqual(self.lib.guard_writes(),field)
