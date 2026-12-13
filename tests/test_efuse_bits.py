# SPDX-License-Identifier: GPL-3.0-or-later
import ctypes,subprocess,unittest
from config import ROOT,BUILD,workspace_init
class EfuseBitTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        workspace_init();output=BUILD/'host';output.mkdir(exist_ok=True);library=output/'libefuse_bits.so';subprocess.run(['cc','-std=gnu17','-O1','-g','-shared','-fPIC','-ffunction-sections','-fdata-sections','-fvisibility=hidden','-Wl,--gc-sections','-fsanitize=undefined',*['-I'+str(ROOT/name) for name in ('source/bootloader','source/include','source')],str(ROOT/'tests/efuse_bits_model.c'),'-o',str(library)],check=True);cls.lib=ctypes.CDLL(str(library));cls.lib.model_mask.argtypes=[ctypes.c_uint,ctypes.c_uint];cls.lib.model_mask.restype=ctypes.c_uint32;cls.lib.model_count.argtypes=[ctypes.c_uint,ctypes.c_uint,ctypes.c_uint32,ctypes.POINTER(ctypes.c_size_t)];cls.lib.model_count.restype=ctypes.c_uint32
    def test_field_masks_include_bit31_and_full_word(self):
        for count,shift in ((1,0),(1,31),(31,0),(31,1),(32,0)):self.assertEqual(self.lib.model_mask(count,shift),((1<<count)-1)<<shift)
    def test_count_encoding_preserves_programmed_bits(self):
        for start,count,previous,remaining,expected in ((30,2,1<<30,1,1<<31),(0,32,0,32,0xffffffff),(0,8,0b00111100,2,3)):
            n=ctypes.c_size_t(remaining);self.assertEqual(self.lib.model_count(start,count,previous,ctypes.byref(n)),expected);self.assertEqual(n.value,0)
    def test_independent_descriptors_follow_field_pointer_order(self):
        out=ctypes.c_uint();self.lib.model_fields.argtypes=[ctypes.POINTER(ctypes.c_uint)];self.lib.model_fields.restype=ctypes.c_int;self.assertEqual(self.lib.model_fields(ctypes.byref(out)),0);self.assertEqual(out.value,0x0305)
