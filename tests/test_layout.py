# SPDX-License-Identifier: GPL-3.0-or-later
import hashlib,itertools,re,struct,tempfile,unittest
from pathlib import Path
from config import ROOT,WORKSPACE
from layout import PARTITIONS,MACROS,verify_source,verify_binary
class LayoutTests(unittest.TestCase):
    def test_source_contract_rejects_moved_resized_or_unencrypted_regions(self):
        verify_source()
        with tempfile.TemporaryDirectory(dir=WORKSPACE/'env/tmp') as name:
            table=Path(name)/'partitions.csv';header=Path(name)/'layout.h';header.write_bytes((ROOT/'source/layout.h').read_bytes());source=(ROOT/'partitions.csv').read_text()
            for old,new in [('0x3c0000','0x278000'),('0x40000','0x30000'),('0x168000,encrypted','0x168000,'),('objects,data','objects,app'),('0x138000,encrypted','0x138000,'),('0x288000','0x289000')]:
                table.write_text(source.replace(old,new))
                with self.subTest(change=old),self.assertRaises(RuntimeError):verify_source(table,header)
            table.write_text(source);header.write_text(header.read_text().replace('344u','343u'))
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

    def test_maximum_record_sizes_and_gc_reserve_cover_all_512_slots(self):
        from config import RESIDENT_SLOTS
        space=lambda n:((32+n+15)&~15)+16
        credential=space(74+4*64+2+1023+112+1+64);rp=space(319);metadata=[space(n) for n in (440,40,48,4)];payload=4096-32
        self.assertEqual((credential,rp,sum(metadata)),(1584,368,752));self.assertEqual(RESIDENT_SLOTS,512)
        self.assertEqual(int(re.search(r'^#define FIDO_SLOTS (\d+)u$',(ROOT/'source/authenticator.h').read_text(),re.M)[1]),RESIDENT_SLOTS)
        for c in range(3):
            for count in range(8):
                for mask in itertools.product((0,1),repeat=4):
                    size=c*credential+count*rp+sum(n*m for n,m in zip(metadata,mask));units=c*3+count+sum(mask)
                    if units<6:self.assertLessEqual(size+credential,payload)
        self.assertEqual(MACROS['STORE_SECTORS'],(4*RESIDENT_SLOTS+4)//6+2);self.assertEqual(MACROS['STORE_END']-MACROS['STORE_BASE'],MACROS['STORE_SECTORS']*4096+2*32768)
