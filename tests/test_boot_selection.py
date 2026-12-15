# SPDX-License-Identifier: GPL-3.0-or-later
import ctypes,subprocess,unittest
from config import ROOT,BUILD,workspace_init
from target import HARDWARE_INCLUDES
class BootSelectionTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        workspace_init();out=BUILD/'host';out.mkdir(exist_ok=True);path=out/'libboot_selection.so';sources=('source/bootloader/selection.c','tests/boot_selection_model.c');subprocess.run(['cc','-std=gnu17','-O1','-shared','-fPIC','-fvisibility=hidden','-ffunction-sections','-fdata-sections','-Wl,--gc-sections','-Wl,-Bsymbolic','-Wl,--no-undefined','-Wno-int-to-pointer-cast','-fsanitize=undefined',*['-I'+str(ROOT/p) for p in ('source','source/bootloader',*HARDWARE_INCLUDES)],*[str(ROOT/p) for p in sources],'-o',str(path)],check=True);cls.lib=ctypes.CDLL(str(path))
    def setUp(self):self.lib.model_selection_reset(0)
    def test_initial_signed_slot_is_published_and_same_selection_does_not_write(self):
        self.assertEqual(self.lib.model_selection_load(0),1);self.assertEqual(self.lib.model_selection_value(2),0);self.assertEqual(self.lib.model_selection_value(0),1);self.assertEqual(self.lib.model_selection_load(0),1);self.assertEqual(self.lib.model_selection_value(0),1)
    def test_failed_candidate_restores_previous_valid_slot(self):
        self.lib.model_selection_record(0,1,2);self.lib.model_selection_record(1,2,1);self.assertEqual(self.lib.model_selection_load(0),1);self.assertEqual(self.lib.model_selection_value(2),0);self.assertEqual(self.lib.model_selection_value(6),3)
    def test_fallback_without_eligible_record_publishes_loaded_slot(self):
        self.lib.model_selection_record(1,2,2);self.assertEqual(self.lib.model_selection_load(0),1);self.assertEqual(self.lib.model_selection_value(2),0);self.assertEqual(self.lib.model_selection_value(3),3)
    def test_read_erase_or_write_error_does_not_report_selection_success(self):
        for error in (1,2,3):self.lib.model_selection_reset(error);self.assertEqual(self.lib.model_selection_load(0),0)
    def test_fallback_to_new_candidate_keeps_startup_confirmation(self):
        self.lib.model_selection_record(0,1,0);self.lib.model_selection_record(1,2,1);self.assertEqual(self.lib.model_selection_load(0),1);self.assertEqual(self.lib.model_selection_value(2),0);self.assertEqual(self.lib.model_selection_value(5),1);self.assertEqual(self.lib.model_selection_value(6),3)
    def test_rejected_slot_is_not_republished(self):
        for state in (3,4):
            self.lib.model_selection_reset(0);self.lib.model_selection_record(0,1,2);self.lib.model_selection_record(1,2,state);self.assertEqual(self.lib.model_selection_load(1),0);self.assertEqual(self.lib.model_selection_value(0),0);self.assertEqual(self.lib.model_selection_load(0),1)
    def test_unrecorded_fallback_preserves_rejected_record(self):
        self.lib.model_selection_record(0,2,4);self.assertEqual(self.lib.model_selection_load(0),1);self.assertEqual(self.lib.model_selection_value(5),4);self.assertEqual(self.lib.model_selection_load(1),0)
    def test_newer_rejection_supersedes_older_record_for_same_slot(self):
        self.lib.model_selection_record(0,1,2);self.lib.model_selection_record(1,3,4);self.assertEqual(self.lib.model_selection_value(2),2);self.assertEqual(self.lib.model_selection_load(0),0)
