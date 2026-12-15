# SPDX-License-Identifier: GPL-3.0-or-later
import ctypes,hashlib,unittest
from build_service import build
class Pin(ctypes.Structure):_fields_=[('salt',ctypes.c_ubyte*16),('hash',ctypes.c_ubyte*32),('length',ctypes.c_ubyte),('retries',ctypes.c_ubyte),('limit',ctypes.c_ubyte),('state',ctypes.c_ubyte)]
class Change(ctypes.Structure):_fields_=[('id',ctypes.c_uint32),('value',ctypes.c_void_p),('size',ctypes.c_uint)]
class CardStorageTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):cls.lib=ctypes.CDLL(str(build()));cls.lib.object_update.argtypes=[ctypes.POINTER(Change),ctypes.c_uint]
    def setUp(self):self.lib.model_card_blank()
    def image(self):
        out=ctypes.create_string_buffer(262144);self.assertEqual(self.lib.model_card_flash(out),len(out));return out.raw
    def counts(self):return self.lib.model_card_program_bytes(),self.lib.model_card_erase_count()
    def read(self,key):
        out=ctypes.create_string_buffer(8192);size=ctypes.c_uint();self.assertEqual(self.lib.object_get(key,out,len(out),ctypes.byref(size)),1);return out.raw[:size.value]
    def update(self,changes):
        buffers=[ctypes.create_string_buffer(value) if value is not None else None for key,value in changes];rows=(Change*len(changes))(*(Change(key,ctypes.cast(buffer,ctypes.c_void_p) if buffer is not None else None,len(value) if value is not None else 0) for (key,value),buffer in zip(changes,buffers)));return self.lib.object_update(rows,len(rows))
    def test_blank_and_populated_probe_never_write_flash(self):
        image=self.image();self.assertEqual(self.lib.objects_probe(),1);self.assertEqual(self.image(),image);self.assertEqual(self.lib.objects_ready(),0);self.assertEqual(self.lib.objects_init(),1);self.assertEqual(self.lib.object_put(0x03001000,b'value',5),1);image=self.image();self.assertEqual(self.lib.objects_probe(),1);self.assertEqual(self.image(),image);self.assertEqual(self.lib.objects_ready(),0);self.assertEqual(self.lib.objects_init(),1)
        self.assertEqual(image[8:12],bytes(4))
    def test_probe_rejects_invalid_authenticated_record(self):
        self.assertEqual(self.lib.objects_init(),1);self.assertEqual(self.lib.object_put(0x03001000,b'value',5),1);self.lib.model_card_corrupt(160);image=self.image();self.assertEqual(self.lib.objects_probe(),0);self.assertEqual(self.image(),image);self.assertEqual(self.lib.objects_ready(),0)
    def test_pin_verifier_matches_independent_pbkdf2(self):
        pin=Pin();self.assertEqual(self.lib.card_pin_set(ctypes.byref(pin),b'123456',6,6,3),1);self.assertEqual(pin.state,3);self.assertEqual(bytes(pin.hash),hashlib.pbkdf2_hmac('sha256',b'123456',bytes(pin.salt),100000));self.assertEqual(self.lib.card_pin_match(ctypes.byref(pin),b'123456',6),1);self.assertEqual(self.lib.card_pin_match(ctypes.byref(pin),b'654321',6),0)
    def test_pin_verifier_and_retry_limit_survive_reboot(self):
        self.assertEqual(self.lib.objects_init(),1);pin=Pin();self.assertEqual(self.lib.card_pin_set(ctypes.byref(pin),b'123456',6,6,3),1);self.assertEqual(self.lib.object_put(0x01001001,ctypes.byref(pin),ctypes.sizeof(pin)),1);self.lib.model_card_reboot();self.assertEqual(self.lib.objects_init(),1);loaded=Pin.from_buffer_copy(self.read(0x01001001));self.assertEqual(bytes(loaded),bytes(pin));self.assertEqual(self.lib.card_pin_verify(0x01001001,ctypes.byref(loaded),b'123456',6),0x9000);self.assertEqual(loaded.retries,3)
    def test_identical_object_and_missing_delete_do_not_program_or_erase(self):
        self.assertEqual(self.lib.objects_init(),1);self.assertEqual(self.lib.object_put(0x03001000,b'value',5),1);before=self.counts();image=self.image();available=self.lib.object_available();self.assertEqual(self.lib.object_put(0x03001000,b'value',5),1);self.assertEqual(self.lib.object_put(0x03001001,None,0),1);self.assertEqual(self.counts(),before);self.assertEqual(self.image(),image);self.assertEqual(self.lib.object_available(),available)
    def test_unchanged_batch_and_empty_namespace_do_not_write(self):
        self.assertEqual(self.lib.objects_init(),1);changes=[(0x01001000,b'first'),(0x01001001,b'other')];self.assertEqual(self.update(changes),1);before=self.counts();image=self.image();self.assertEqual(self.update([*changes,(0x03001000,None)]),1);self.assertEqual(self.lib.object_clear(3),1);self.assertEqual(self.counts(),before);self.assertEqual(self.image(),image)
    def test_one_effective_batch_change_appends_without_bank_erase(self):
        self.assertEqual(self.lib.objects_init(),1);self.assertEqual(self.update([(0x03001000,b'first'),(0x03001001,b'other')]),1);programs,erases=self.counts();self.assertEqual(self.update([(0x03001000,b'fresh'),(0x03001001,b'other'),(0x03001002,None)]),1);self.assertEqual(self.counts(),(programs+80,erases));self.lib.model_card_reboot();self.assertEqual(self.lib.objects_init(),1);self.assertEqual(self.read(0x03001000),b'fresh');self.assertEqual(self.read(0x03001001),b'other')
    def test_multiple_effective_changes_append_atomic_transaction(self):
        self.assertEqual(self.lib.objects_init(),1);self.assertEqual(self.update([(0x03001000,b'first'),(0x03001001,b'other')]),1);programs,erases=self.counts();self.assertEqual(self.update([(0x03001000,b'fresh'),(0x03001001,b'newer')]),1);self.assertEqual(self.counts(),(programs+256,erases));self.lib.model_card_reboot();self.assertEqual(self.lib.objects_init(),1);self.assertEqual(self.read(0x03001000),b'fresh');self.assertEqual(self.read(0x03001001),b'newer')
    def test_noop_detection_authenticates_the_existing_value(self):
        self.assertEqual(self.lib.objects_init(),1);self.assertEqual(self.lib.object_put(0x03001000,b'value',5),1);self.lib.model_card_corrupt(160);before=self.counts();self.assertEqual(self.lib.object_put(0x03001000,b'value',5),0);self.assertEqual(self.lib.objects_ready(),0);self.assertEqual(self.counts(),before)
    def test_pin_attempts_keep_their_required_persistent_writes(self):
        self.assertEqual(self.lib.objects_init(),1);pin=Pin();self.assertEqual(self.lib.card_pin_set(ctypes.byref(pin),b'123456',6,6,3),1);self.assertEqual(self.lib.object_put(0x01001001,ctypes.byref(pin),ctypes.sizeof(pin)),1);programs,erases=self.counts();self.assertEqual(self.lib.card_pin_verify(0x01001001,ctypes.byref(pin),b'123456',6),0x9000);self.assertEqual(self.counts(),(programs+160,erases));self.assertEqual(self.lib.card_pin_verify(0x01001001,ctypes.byref(pin),b'654321',6),0x63c2);self.assertEqual(self.counts(),(programs+240,erases));self.lib.model_card_reboot();self.assertEqual(self.lib.objects_init(),1);stored=Pin.from_buffer_copy(self.read(0x01001001));self.assertEqual(stored.retries,2)

    def test_small_authenticated_delta_and_power_cut_recovery(self):
        key=0x03001000;old=b'x'*2180+bytes(4);new=old[:-4]+b'\x01\x00\x00\x00';self.assertEqual(self.lib.objects_init(),1);self.assertEqual(self.lib.object_put(key,old,len(old)),1);self.lib.model_card_snapshot()
        for cut in range(6):
            self.lib.model_card_restore();self.assertEqual(self.lib.objects_init(),1);before=self.counts();self.lib.model_card_cut(cut);ok=self.lib.object_patch(key,new,len(new),2180,4);self.assertEqual(bool(ok),cut>=5);self.lib.model_card_reboot();self.assertEqual(self.lib.objects_init(),1);self.assertEqual(self.read(key),new if ok else old)
            if ok:self.assertEqual(self.counts(),(before[0]+80,before[1]))
            latest=old[:-4]+b'\x02\x00\x00\x00';self.assertEqual(self.lib.object_patch(key,latest,len(latest),2180,4),1);self.assertEqual(self.read(key),latest)
    def test_delta_survives_compaction_and_reboot(self):
        key=0x03001000;old=b'x'*2180+bytes(4);self.assertEqual(self.lib.objects_init(),1);self.assertEqual(self.lib.object_put(key,old,len(old)),1);before=self.counts()
        for i in range(1,1660):
            new=old[:-4]+i.to_bytes(4,'little');self.assertEqual(self.lib.object_patch(key,new,len(new),2180,4),1)
        self.assertEqual(self.image()[131072:131076],b'SOB1');self.assertEqual(self.counts()[1],before[1]);self.lib.model_card_reboot();self.assertEqual(self.lib.objects_init(),1);self.assertEqual(self.read(key),new)
    def test_erase_proof_is_invalidated_by_write_and_reboot(self):
        self.assertEqual(self.lib.object_flash_erase(0),1);before=self.counts();self.assertEqual(self.lib.object_flash_erase(0),1);self.assertEqual(self.counts(),before);self.assertEqual(self.lib.object_flash_write(0,b'x'*16,16),1);self.assertEqual(self.lib.object_flash_erase(0),1);self.assertEqual(self.counts()[1],before[1]+1);self.lib.model_card_reboot();self.assertEqual(self.lib.object_flash_erase(0),1);self.assertEqual(self.counts()[1],before[1]+2)
