# SPDX-License-Identifier: GPL-3.0-or-later
import unittest
from unittest.mock import patch
import emulate
TABLE={**{'KEY_PURPOSE_'+str(i):(88+4*i,4) for i in range(6)},**{'WR_DIS.KEY_PURPOSE_'+str(i):(8+i,1) for i in range(6)},**{'WR_DIS.BLOCK_KEY'+str(i):(23+i,1) for i in range(6)},**{'RD_DIS.BLOCK_KEY'+str(i):(32+i,1) for i in range(6)}}
class EmulatorToolTests(unittest.TestCase):
    def test_compact_qemu_layout_preserves_roots_and_xts_half_order(self):
        roots=[bytes(range(32*i,32*i+32)) for i in range(4)]
        with patch.object(emulate,'field_table',return_value=TABLE):
            data=emulate.seeded_efuses(roots);self.assertEqual(len(data),1024)
            for i,purpose in enumerate((8,7,2,3)):
                self.assertEqual(emulate.field(data,'KEY_PURPOSE_'+str(i)),purpose);self.assertEqual(data[112+32*i:144+32*i],roots[i] if i<2 else roots[i][::-1])
                for name in ('WR_DIS.KEY_PURPOSE_','WR_DIS.BLOCK_KEY','RD_DIS.BLOCK_KEY'):self.assertEqual(emulate.field(data,name+str(i)),1)
    def test_field_update_preserves_unrelated_bits_and_rejects_overflow(self):
        with patch.object(emulate,'field_table',return_value=TABLE):
            data=bytearray(b'\xff'*1024);emulate.field(data,'KEY_PURPOSE_2',3);self.assertEqual(emulate.field(data,'KEY_PURPOSE_2'),3);self.assertEqual(emulate.field(data,'KEY_PURPOSE_1'),15)
            with self.assertRaises(ValueError):emulate.field(data,'KEY_PURPOSE_2',16)
    def test_invalid_device_name_is_rejected_before_toolchain_access(self):
        for name in ('../device','','a/b','x'*49):
            with self.subTest(name=name),self.assertRaises(ValueError):emulate.prepare(name)
    def test_gdb_result_marker_accepts_constant_and_target_expression(self):
        from emulation_suite import check,values
        self.assertIn('(1)',check('ready',1));self.assertIn('(crypto_init())',check('init','crypto_init()'));self.assertEqual(values('S3EMU:ready=1\nS3EMU:result=978999973\n'),{'ready':1,'result':978999973})
