# SPDX-License-Identifier: GPL-3.0-or-later
import hashlib,struct,tempfile,unittest
from pathlib import Path
from config import ROOT,WORKSPACE
from layout import PARTITIONS,verify_source,verify_binary
class LayoutTests(unittest.TestCase):
    def test_source_contract_rejects_moved_resized_or_unencrypted_regions(self):
        verify_source()
        with tempfile.TemporaryDirectory(dir=WORKSPACE/'env/tmp') as name:
            table=Path(name)/'partitions.csv';header=Path(name)/'layout.h';header.write_bytes((ROOT/'firmware/layout.h').read_bytes());source=(ROOT/'partitions.csv').read_text()
            for old,new in [('0x3c0000','0x3b0000'),('0x40000','0x30000'),('0x120000,encrypted','0x120000,'),('objects,data','objects,app')]:
                table.write_text(source.replace(old,new))
                with self.subTest(change=old),self.assertRaises(RuntimeError):verify_source(table,header)
            table.write_text(source);header.write_text(header.read_text().replace('272u','271u'))
            with self.assertRaises(RuntimeError):verify_source(table,header)
    def test_binary_contract_rejects_tamper_and_checksums_for_changed_layout(self):
        body=b''.join(struct.pack('<HBBII16sI',0x50aa,kind,subtype,offset,size,label.encode(),flags) for label,kind,subtype,offset,size,flags in PARTITIONS)
        def table(raw):return raw+b'\xeb\xeb'+b'\xff'*14+hashlib.md5(raw).digest()+b'\xff'*32
        verify_binary(table(body))
        for at in (0,2,3,4,8,12,28,128+4,128+28):
            bad=bytearray(body);bad[at]^=1
            with self.subTest(offset=at),self.assertRaises(RuntimeError):verify_binary(table(bytes(bad)))
        bad=bytearray(table(body));bad[len(body)+16]^=1
        with self.assertRaises(RuntimeError):verify_binary(bytes(bad))
        with self.assertRaises(RuntimeError):verify_binary(body)
