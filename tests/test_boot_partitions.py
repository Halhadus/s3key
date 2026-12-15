# SPDX-License-Identifier: GPL-3.0-or-later
import ctypes,subprocess,unittest
from config import ROOT,BUILD,workspace_init
from target import HARDWARE_INCLUDES
from partition import generate
class BootPartitionTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        workspace_init();out=BUILD/'host';out.mkdir(exist_ok=True);path=out/'libboot_partitions.so';subprocess.run(['cc','-std=gnu17','-O1','-shared','-fPIC','-Wl,-Bsymbolic','-Wl,--no-undefined','-fsanitize=undefined',*['-I'+str(ROOT/p) for p in ('source','source/bootloader',*HARDWARE_INCLUDES)],str(ROOT/'source/bootloader/partitions.c'),str(ROOT/'tests/boot_partition_model.c'),'-o',str(path)],check=True);cls.lib=ctypes.CDLL(str(path))
    def test_fixed_layout_selects_only_two_application_slots(self):
        data=generate();self.assertEqual(self.lib.model_partitions(data,len(data),0,6),1);self.assertEqual([self.lib.model_partition_state(i) for i in range(6)],[2,0x10000,0x20000,0xa0000,1,1])
    def test_different_layout_and_verification_error_clear_state_and_unmap(self):
        good=generate()
        for offset in (2,3,4,8,12,32+4,64+4,96+28,128+4,128+8,128+28,160+28):
            data=bytearray(good);data[offset]^=1;self.assertEqual(self.lib.model_partitions(bytes(data),len(data),0,6),0);self.assertEqual(self.lib.model_partition_state(0),0);self.assertEqual(self.lib.model_partition_state(5),1)
        for error,count in ((-1,6),(0,5),(0,7)):
            self.assertEqual(self.lib.model_partitions(good,len(good),error,count),0);self.assertEqual(self.lib.model_partition_state(0),0);self.assertEqual(self.lib.model_partition_state(5),1)
