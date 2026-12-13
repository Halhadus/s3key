# SPDX-License-Identifier: GPL-3.0-or-later
import subprocess,unittest
from target import HARDWARE_INCLUDES
from config import ROOT,BUILD
class BootUartTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.output=BUILD/'host/boot-uart';cls.output.parent.mkdir(parents=True,exist_ok=True);includes=['source/bootloader','source',*HARDWARE_INCLUDES];subprocess.run(['cc','-std=gnu17','-O1','-Wno-int-to-pointer-cast',*['-I'+str(ROOT/path) for path in includes],str(ROOT/'tests/boot_uart_model.c'),'-o',str(cls.output)],check=True)
    def test_active_uart_transmits(self):subprocess.run([str(self.output),'active'],check=True,timeout=5)
    def test_hex_digit_encoding(self):subprocess.run([str(self.output),'hex'],check=True,timeout=5)
    def test_uart_restarts_after_peripheral_reset(self):subprocess.run([str(self.output),'gated'],check=True,timeout=5)
    def test_full_fifo_returns_without_waiting_forever(self):subprocess.run([str(self.output),'full'],check=True,timeout=5)
