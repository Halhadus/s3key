# SPDX-License-Identifier: GPL-3.0-or-later
import ctypes,subprocess,unittest
from config import ROOT,BUILD,workspace_init
class UsbControllerTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        workspace_init();out=BUILD/'host';out.mkdir(exist_ok=True);path=out/'libusb_controller.so';subprocess.run(['cc','-std=gnu17','-O1','-g','-shared','-fPIC','-Wl,-Bsymbolic','-Wl,--no-undefined','-fsanitize=undefined',*['-I'+str(ROOT/p) for p in ('source',)],str(ROOT/'source/usb_dwc2_common.c'),str(ROOT/'source/usb_fifo_io.c'),str(ROOT/'tests/usb_controller_model.c'),'-o',str(path)],check=True);cls.lib=ctypes.CDLL(str(path))
    def test_internal_full_speed_phy_and_pio_interrupts(self):
        self.assertEqual(self.lib.model_controller_init(0),1);config=self.lib.model_controller_value(0);self.assertTrue(config&(1<<6));self.assertEqual((config>>10)&15,5);self.assertEqual(config&7,7);self.assertFalse(self.lib.model_controller_value(1)&1);self.assertEqual(self.lib.model_controller_value(2),1<<4)
    def test_fifo_flush_and_deinit_gate_the_controller_clock(self):
        self.assertEqual(self.lib.model_controller_init(0),1);self.assertEqual(self.lib.model_controller_stop(),1);self.assertEqual(self.lib.model_controller_value(3)&(1<<4|1<<5),0);self.assertEqual(self.lib.model_controller_value(4)&3,3)
    def test_incomplete_reset_is_bounded_and_unknown_core_is_rejected(self):self.assertEqual(self.lib.model_controller_init(1),-1);self.assertEqual(self.lib.model_controller_init(2),0)
    def test_fifo_word_writes_preserve_unaligned_tail(self):
        for size in range(10):
            data=bytes(range(1,size+1));last=(size-1)//4*4 if size else 0;expected=int.from_bytes(data[last:].ljust(4,b'\0'),'little') if size else 0xa5a5a5a5;self.assertEqual(self.lib.model_fifo_write(data,size)&0xffffffff,expected)
    def test_fifo_word_reads_do_not_overwrite_tail(self):
        for size in range(10):
            out=ctypes.create_string_buffer(b'\xa5'*16,16);self.lib.model_fifo_read(out,size);self.assertEqual(out.raw[:size],(bytes.fromhex('12345678')*3)[:size]);self.assertEqual(out.raw[size:],b'\xa5'*(16-size))
