# SPDX-License-Identifier: GPL-3.0-or-later
import ctypes,subprocess,unittest
from config import ROOT,BUILD,workspace_init
class HeapTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        workspace_init();out=BUILD/'host';out.mkdir(exist_ok=True);target=out/'libheap.so';subprocess.run(['cc','-std=c11','-shared','-fPIC','-Wl,-Bsymbolic','-fsanitize=undefined','-I'+str(ROOT/'source'),str(ROOT/'source/heap.c'),str(ROOT/'tests/heap_model.c'),'-o',str(target)],check=True);cls.lib=ctypes.CDLL(str(target))
        for name in ('s3_alloc','s3_calloc','s3_realloc'):getattr(cls.lib,name).restype=ctypes.c_void_p
        cls.lib.s3_alloc.argtypes=[ctypes.c_size_t];cls.lib.s3_calloc.argtypes=[ctypes.c_size_t,ctypes.c_size_t];cls.lib.s3_realloc.argtypes=[ctypes.c_void_p,ctypes.c_size_t];cls.lib.s3_free.argtypes=[ctypes.c_void_p];cls.lib.s3_heap_available.restype=ctypes.c_size_t
    def setUp(self):self.lib.model_heap_reset();self.available=self.lib.s3_heap_available()
    def test_allocation_alignment_and_coalescing(self):
        pointers=[self.lib.s3_alloc(n) for n in (1,16,17,257,1024)];self.assertTrue(all(p and p%16==0 for p in pointers))
        for index in (1,3,2,0,4):self.lib.s3_free(pointers[index])
        self.assertEqual(self.lib.s3_heap_available(),self.available);self.assertTrue(self.lib.s3_alloc(self.available))
    def test_calloc_and_allocation_overflow(self):
        p=self.lib.s3_calloc(9,17);self.assertEqual(ctypes.string_at(p,153),bytes(153));self.lib.s3_free(p);self.assertFalse(self.lib.s3_alloc(0));self.assertFalse(self.lib.s3_calloc(ctypes.c_size_t(-1).value,2));self.assertFalse(self.lib.s3_alloc(ctypes.c_size_t(-1).value))
    def test_realloc_preserves_contents_and_failure_keeps_old_allocation(self):
        p=self.lib.s3_alloc(64);ctypes.memmove(p,bytes(range(64)),64);q=self.lib.s3_realloc(p,1024);self.assertTrue(q);self.assertEqual(ctypes.string_at(q,64),bytes(range(64)));self.assertFalse(self.lib.s3_realloc(q,32768));self.assertEqual(ctypes.string_at(q,64),bytes(range(64)));r=self.lib.s3_realloc(q,17);self.assertEqual(ctypes.string_at(r,17),bytes(range(17)));self.lib.s3_free(r);self.assertEqual(self.lib.s3_heap_available(),self.available)
    def test_freed_and_truncated_storage_is_cleared(self):
        p=self.lib.s3_alloc(512);ctypes.memset(p,0xa5,512);self.lib.s3_free(p);q=self.lib.s3_alloc(512);self.assertEqual(ctypes.string_at(q,512),bytes(512));ctypes.memset(q,0x47,512);r=self.lib.s3_realloc(q,32);self.assertEqual(ctypes.string_at(r,32),bytes([0x47])*32);self.lib.s3_free(r)
