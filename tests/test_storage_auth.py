# SPDX-License-Identifier: GPL-3.0-or-later
import binascii,ctypes,hashlib,hmac,unittest
import test_protocols as protocol
import support
BASE=0x120000
SIZE=0x158000
def crc(data):return binascii.crc32(data)^0xffffffff
def records(image):
    for sector in range(0,len(image),4096):
        if image[sector:sector+4]!=b'SEC3':continue
        at=sector+32
        while at+32<=sector+4096 and image[at:at+4]==b'HDR3':
            header=image[at:at+16];size=int.from_bytes(header[4:6],'little');key=header[6]|(header[7]>>3)<<8;total=((32+size+15)&~15)+16
            yield sector,at,header,key,image[at+32:at+32+size],image[at+total-16:at+total]
            at+=total
class StorageAuthenticationTests(unittest.TestCase):
    def setUp(self):self.lib=protocol.APP;self.lib.host_init()
    def image(self):
        out=ctypes.create_string_buffer(SIZE);self.assertEqual(self.lib.host_raw_read(BASE,out,SIZE),1);return out.raw
    def test_blob_staging_uses_platform_memory_and_scrubs_on_abort(self):
        self.lib.platform_blob_buffer.restype=ctypes.c_void_p;pointer=self.lib.platform_blob_buffer();self.assertTrue(pointer);self.assertEqual(self.lib.storage_blob_begin(17),1);self.assertEqual(self.lib.storage_blob_write(0,b'X'*17,17),1);self.assertEqual(ctypes.string_at(pointer,17),b'X'*17);self.lib.storage_blob_abort();self.assertEqual(ctypes.string_at(pointer,32768),bytes(32768));self.assertEqual(self.lib.storage_blob_write(0,b'X',1),0)

    def test_sector_and_record_tags_match_independent_hmac(self):
        protocol.registration(rk=True);image=self.image();key=hmac.digest(b'G'*32,b'S3Key-journal-auth-v3','sha256');seen=set();count=0
        for sector,at,header,index,payload,tag in records(image):
            if sector not in seen:self.assertEqual(image[sector+16:sector+32],hmac.digest(key,image[sector:sector+16],'sha256')[:16]);seen.add(sector)
            self.assertEqual(image[sector+12:sector+16],bytes(4))
            if index==1024:self.assertEqual(payload[436:440],bytes(4))
            self.assertEqual(tag,hmac.digest(key,header+payload,'sha256')[:16]);self.assertEqual(int.from_bytes(header[12:16],'little'),crc(header[4:12]+payload));count+=1
        self.assertGreater(count,2);self.lib.host_reboot();self.assertEqual(self.lib.host_storage_ok(),1);self.assertEqual(self.lib.credential_count(),1)
    def test_unrecognized_store_is_rejected_without_rewriting(self):
        image=b'other-store'+b'\xff'*(0x168000-11);self.lib.host_load(BASE,image,len(image));before=self.lib.host_program_count();self.assertEqual(self.lib.storage_load(),0);self.assertEqual(self.lib.host_storage_ok(),0);self.assertEqual(self.image(),image[:SIZE]);self.assertEqual(self.lib.host_program_count(),before)
    def test_current_probe_is_read_only_and_unloads_authority(self):
        image=self.image();before=self.lib.host_program_count();self.assertEqual(self.lib.storage_probe(),1);self.assertEqual(self.image(),image);self.assertEqual(self.lib.host_program_count(),before);self.assertEqual(self.lib.host_storage_ok(),0);self.assertEqual(self.lib.storage_load(),1)
    def test_blank_probe_does_not_format_flash(self):
        image=b'\xff'*0x168000;self.lib.host_load(BASE,image,len(image));before=self.lib.host_program_count();self.assertEqual(self.lib.storage_probe(),1);self.assertEqual(self.image(),image[:SIZE]);self.assertEqual(self.lib.host_program_count(),before);self.assertEqual(self.lib.storage_load(),1)
    def test_counter_journal_collection_preserves_resident_state(self):
        cid,_,_=protocol.registration(rk=True);writes=(SIZE//4096)*9
        for counter in range(writes):self.lib.host_set_counter(counter+1);self.assertEqual(self.lib.storage_commit(),1)
        self.assertGreater(sum(self.lib.host_erase_count(sector) for sector in range(BASE//4096,(BASE+SIZE)//4096)),SIZE//4096);self.lib.host_reboot();self.assertEqual(self.lib.host_storage_ok(),1);self.assertEqual(self.lib.credential_count(),1);self.assertEqual(self.lib.host_counter(),writes);protocol.dec(protocol.assertion(cid)[0])
    def blob_counts(self):return self.lib.host_program_count(),sum(self.lib.host_erase_count(sector) for sector in range(1024))
    def send_blob(self,data):
        self.assertEqual(self.lib.storage_blob_begin(len(data)),1)
        for at in range(0,len(data),960):self.assertEqual(self.lib.storage_blob_write(at,data[at:at+960],len(data[at:at+960])),1)
        return self.lib.storage_blob_finish()
    def test_incomplete_and_rejected_blob_transfers_do_not_write_flash(self):
        before=self.blob_counts();self.assertEqual(self.lib.storage_blob_begin(32),1);self.assertEqual(self.lib.storage_blob_write(0,b'partial',7),1);self.lib.storage_blob_abort();self.assertEqual(self.blob_counts(),before);self.assertEqual(self.send_blob(b'\x80'+bytes(16)),0);self.assertEqual(self.blob_counts(),before);self.lib.host_reboot();self.assertEqual(self.lib.host_storage_ok(),1)
    def test_identical_blob_reuses_bank_and_import_reference(self):
        content=b'\x80';data=content+hashlib.sha256(content).digest()[:16];before=self.blob_counts();self.assertEqual(self.send_blob(data),1);self.assertEqual(self.blob_counts(),before);self.assertEqual(self.lib.storage_import_begin(),1);before=self.blob_counts();self.assertEqual(self.send_blob(data),1);self.assertEqual(self.blob_counts(),before);self.assertEqual(self.lib.storage_import_finish(),1);self.lib.host_reboot();out=ctypes.create_string_buffer(len(data));self.assertEqual(self.lib.storage_blob_read(0,out,len(data)),1);self.assertEqual(out.raw,data)
    def test_changed_maximum_blob_is_published_once_and_survives_reboot(self):
        import cbor2
        content=cbor2.dumps([bytes(32748)]);self.assertEqual(len(content),32752);data=content+hashlib.sha256(content).digest()[:16];programs,erases=self.blob_counts();self.assertEqual(self.send_blob(data),1);self.assertEqual(self.blob_counts()[1],erases+8);self.assertGreater(self.blob_counts()[0],programs);self.lib.host_reboot();self.assertEqual(self.lib.host_storage_ok(),1);out=ctypes.create_string_buffer(len(data));self.assertEqual(self.lib.storage_blob_read(0,out,len(data)),1);self.assertEqual(out.raw,data);before=self.blob_counts();self.assertEqual(self.send_blob(data),1);self.assertEqual(self.blob_counts(),before)
    def test_changed_import_blob_and_later_identical_upload_survive_reboot(self):
        import cbor2
        content=cbor2.dumps([b'import']);data=content+hashlib.sha256(content).digest()[:16];self.assertEqual(self.lib.storage_import_begin(),1);before=self.blob_counts();self.assertEqual(self.send_blob(data),1);self.assertEqual(self.blob_counts()[1],before[1]+8);self.assertEqual(self.lib.storage_import_finish(),1);self.lib.host_reboot();self.assertEqual(self.lib.host_storage_ok(),1);out=ctypes.create_string_buffer(len(data));self.assertEqual(self.lib.storage_blob_read(0,out,len(data)),1);self.assertEqual(out.raw,data);before=self.blob_counts();self.assertEqual(self.send_blob(data),1);self.assertEqual(self.blob_counts(),before);self.lib.host_reboot();self.assertEqual(self.lib.host_storage_ok(),1);self.assertEqual(self.lib.storage_blob_read(0,out,len(data)),1);self.assertEqual(out.raw,data)
