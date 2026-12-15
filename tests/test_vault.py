# SPDX-License-Identifier: GPL-3.0-or-later
import contextlib,ctypes,hashlib,hmac,json,struct,sys,unittest,uuid
from pathlib import Path
from unittest.mock import patch
from config import ROOT
from vault_reference import VaultState,Vault,parse_info,seal_transport,open_transport,stretch,make_config
from card import Session,CardError
from build_service import build
class Connection:
    def __init__(self,lib):self.lib=lib
    def transmit(self,packet):
        out=ctypes.create_string_buffer(8300);n=self.lib.smartcard_request(packet,len(packet),out);return out.raw[:n]
    def close(self):pass
class VaultError(RuntimeError):
    def __init__(self,status):self.status=status;super().__init__(f'Vault status {status:04x}')
class VaultSession:
    def __init__(self,lib,cid):self.lib=lib;self.cid=cid;self.selected=self.command(0)
    def command(self,op,slot=0,data=b''):
        request=bytes([op,slot])+data;out=ctypes.create_string_buffer(4176);n=self.lib.vault_request(self.cid,request,len(request),out);reply=out.raw[:n];status=int.from_bytes(reply[:2],'big')
        if status!=0x9000:raise VaultError(status)
        return reply[2:]
class Transport:
    def __init__(self,lib):self.lib=lib;self.next_cid=1
    @contextlib.contextmanager
    def vault(self):
        session=VaultSession(self.lib,self.next_cid);self.next_cid+=1
        try:yield session
        finally:session.command(2)
    @contextlib.contextmanager
    def card(self,application):yield Session(Connection(self.lib),application)
class VaultTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):cls.lib=ctypes.CDLL(str(build()))
    def setUp(self):self.lib.model_card_blank();self.lib.model_vault_blank();self.transport=Transport(self.lib);self.state=VaultState(self.transport)
    def test_missing_record_and_flash_read_failure_have_distinct_status(self):
        self.state.unlock('vault password!',True);self.state.save({'type':'login','name':'Entry'})
        with self.transport.vault() as session:
            v=Vault(session);v.authenticate(self.state.auth)
            with self.assertRaisesRegex(ValueError,'Entry not found'):v.command(0x20,1)
            self.lib.model_vault_fail(1,0)
            try:
                with self.assertRaisesRegex(ValueError,'Vault status 6581'):v.command(0x20,0)
            finally:self.lib.model_vault_fail(0,0)
            with self.assertRaises(VaultError) as closed:session.command(1)
            self.assertEqual(closed.exception.status,0x6982);session.selected=session.command(0)
    def test_flash_write_failure_is_not_reported_as_full(self):
        self.state.unlock('vault password!',True)
        with self.transport.vault() as session:
            v=Vault(session);v.authenticate(self.state.auth);self.lib.model_vault_fail(0,1)
            try:
                with self.assertRaisesRegex(ValueError,'Vault status 6581'):v.command(0x21,0,b'\x00\x1c'+b'x'*56)
            finally:self.lib.model_vault_fail(0,0);self.lib.vault_reset();session.selected=session.command(0)
    def test_storage_revision_changes_on_mutation_and_survives_channel_close(self):
        self.state.unlock('vault password!',True)
        before=self.state.revision;self.assertEqual(len(before),16)
        with self.transport.vault() as session:
            v=Vault(session);v.authenticate(self.state.auth);self.assertEqual(v.command(0x26),before)
        self.state.save({'type':'login','name':'One'});after=self.state.revision;self.assertNotEqual(before,after)
        with self.transport.vault() as session:
            v=Vault(session);v.authenticate(self.state.auth);self.assertEqual(v.command(0x26),after);v.command(0x20,0);self.assertEqual(v.command(0x26),after)
        self.state.delete(0);self.assertNotEqual(self.state.revision,after)
    def test_interrupted_record_publication_recovers_old_or_new_record(self):
        self.state.unlock('vault password!',True);auth,_=stretch('vault password!',self.state.salt);old=b'\x00\x1c'+b'a'*56;new=b'\x00\x1c'+b'b'*56
        with self.transport.vault() as session:
            v=Vault(session);v.authenticate(auth,password=True);v.command(0x21,0,old)
        self.lib.model_vault_snapshot()
        for cut in range(10):
            with self.subTest(cut=cut):
                self.lib.model_vault_restore();session=VaultSession(self.lib,0x1234);v=Vault(session);v.authenticate(auth,password=True);self.lib.model_vault_cut(cut)
                try:v.command(0x21,0,new)
                except ValueError as error:self.assertIn('6581',str(error))
                finally:self.lib.model_vault_cut(-1);self.lib.vault_reset()
                with self.transport.vault() as session:
                    v=Vault(session);v.authenticate(auth,password=True);self.assertEqual(v.command(0x20,0),new if cut>=8 else old)
    def test_interrupted_vault_reset_recovers_complete_bank(self):
        self.state.unlock('vault password!',True);self.state.save({'type':'login','name':'Entry'});self.lib.model_vault_snapshot()
        # After a power cut the erased-state proof is lost; erase the inactive bank again.
        for cut in (0,1,155,156,157,162,163,164):
            with self.subTest(cut=cut):
                self.lib.model_vault_restore();session=VaultSession(self.lib,0x1234);self.lib.model_vault_cut(cut)
                try:session.command(4,data=b'\xde\xad')
                except VaultError as error:self.assertEqual(error.status,0x6581)
                finally:self.lib.model_vault_cut(-1);self.lib.vault_reset()
                with self.transport.vault() as session:
                    info=parse_info(session.selected);self.assertEqual(info['configured'],cut<164);self.assertEqual(bool(info['bitmap'][0]&1),cut<164)
    def test_complete_vault_round_trip_and_password_change(self):
        self.state.unlock('first password!',True);self.state.save({'type':'folder','name':'Work'});folder=self.state.entries[0]['id'];self.state.save({'type':'login','name':'Account','username':'alice','password':'secret','uris':[{'uri':'https://example.com','match':'default'}],'folder':folder,'passkeys':['a'*64],'oath':'dG90cA=='})
        self.assertNotIn('password',self.state.summary()['entries'][1]);self.assertEqual(self.state.reveal(1)['password'],'secret');before=self.state.dek;self.state.change_password('second password!');self.assertEqual(before,self.state.dek);self.lib.model_card_reboot();self.state.lock();self.state.unlock('second password!');self.assertEqual(self.state.reveal(1)['username'],'alice')
        with self.assertRaises(ValueError):self.state.delete(0)
        self.state.delete(1);self.state.delete(0);self.assertEqual(self.state.entries,{})
    def test_encrypted_backup_preserves_oath_and_drops_passkeys(self):
        from card import tlv
        self.state.unlock('vault password!',True)
        totp=b'test-secret-12345678';hotp=b'other-secret-1234567';hotp_record=bytes([4,len(hotp),0x12,8,2])+(2**40+3).to_bytes(8,'big')+bytes(8)+b'hotp'+hotp
        with self.transport.card('oath') as s:
            s.command(1,data=tlv(0x71,b'oath')+tlv(0x73,b'\x21\x06'+totp)+b'\x78\x02');s.command(7,data=hotp_record);before=s.command(6,data=b'\0')
        self.state.save({'type':'login','name':'Entry','password':'private','passkeys':['b'*64],'oath':'b2F0aA=='});backup=self.state.export('backup password!');self.assertNotIn(b'private',backup);self.assertNotIn(totp,backup);self.assertNotIn(hotp,backup)
        with self.assertRaisesRegex(ValueError,'conflict'):self.state.import_data(backup,'backup password!')
        with self.transport.card('oath') as s:
            s.command(2,data=tlv(0x71,b'oath'));s.command(2,data=tlv(0x71,b'hotp'))
        self.state.import_data(backup,'backup password!');row=self.state.reveal(1);self.assertNotIn('passkeys',row);self.assertEqual(row['oath'],'b2F0aA==');self.assertNotEqual(row['id'],self.state.reveal(0)['id'])
        with self.transport.card('oath') as s:self.assertEqual(s.command(6,data=b'\0'),before);self.assertEqual(s.command(6,data=b'\1'),b'')
    def test_vault_and_card_storage_are_independent(self):
        with self.transport.card('oath') as s:s.command(1,data=bytes.fromhex('71016173162106')+b'12345678901234567890')
        self.state.unlock('vault password!',True);self.state.save({'type':'login','name':'Entry'});self.lib.model_card_reboot();self.state.unlock('vault password!');self.assertEqual(len(self.state.entries),1)
        with self.transport.vault() as s:s.command(4,data=b'\xde\xad')
        with self.transport.card('oath') as s:self.assertTrue(s.command(0xa1))
    def test_authentication_retries_persist_and_success_restores_them(self):
        self.state.unlock('vault password!',True);self.state.lock()
        with self.assertRaises(VaultError):self.state.unlock('wrong password!')
        self.lib.model_card_reboot()
        with self.transport.vault() as s:self.assertEqual(parse_info(s.selected)['retries'],7)
        self.state.unlock('vault password!')
        with self.transport.vault() as s:self.assertEqual(parse_info(s.selected)['retries'],8)
    def test_information_does_not_expose_password_verifier(self):
        self.state.unlock('vault password!',True)
        with self.transport.vault() as s:
            info=parse_info(s.selected);self.assertEqual(len(s.selected),126)
            credential,_=stretch('vault password!',info['salt']);stored=ctypes.create_string_buffer(145);length=ctypes.c_uint()
            self.assertEqual(self.lib.vault_store_get(0x04000001,stored,145,ctypes.byref(length)),1);self.assertEqual(length.value,145)
            verifier=hmac.digest(bytes([0x47])*32,b'S3Key vault verifier'+info['salt']+credential,'sha256');self.assertEqual(stored.raw[20:52],verifier);self.assertNotIn(self.state.dek,stored.raw);self.assertNotIn(credential,stored.raw);wrap=hmac.digest(bytes([0x47])*32,b'S3Key vault wrap'+info['salt']+credential,'sha256');self.assertEqual(open_transport(wrap,b'data key',stored.raw[52:112]),self.state.dek);self.assertNotIn(self.state.auth,stored.raw);self.assertEqual(stored.raw[112:144],hashlib.sha256(self.state.dek).digest())
            for secret in (credential,verifier,self.state.dek,self.state.auth):self.assertNotIn(secret,s.selected)
            v=Vault(s);keys=v.authenticate(credential,password=True);self.assertEqual(keys[:32],self.state.dek);self.assertNotEqual(keys[32:],self.state.auth)
            for secret in (credential,verifier,self.state.dek,self.state.auth):self.assertNotIn(secret,s.command(1))
    def test_invalid_configuration_can_be_erased_over_hid(self):
        self.assertTrue(self.lib.vault_store_init());self.assertTrue(self.lib.vault_store_put(0x04000001,b'x'*113,113));self.lib.vault_reset()
        with self.transport.vault() as s:
            info=parse_info(s.selected);self.assertTrue(info['configured']);self.assertEqual(info['retries'],0)
            with self.assertRaises(VaultError) as blocked:Vault(s).authenticate(bytes(32),password=True)
            self.assertEqual(blocked.exception.status,0x6983);self.assertFalse(parse_info(s.command(4,data=b'\xde\xad'))['configured'])
        self.state.unlock('vault password!',True);self.assertTrue(self.state.unlocked())
    def test_password_change_rejects_an_incorrect_data_key(self):
        self.state.unlock('vault password!',True);old=self.state.auth;config,_=make_config('another password!')
        with self.transport.vault() as s:
            v=Vault(s);v.authenticate(old)
            with self.assertRaisesRegex(ValueError,'6a80'):v.change_config(config+bytes(32))
        self.state.lock();self.state.unlock('vault password!');self.assertNotEqual(self.state.auth,old)
    def test_random_token_is_rotated_on_password_change(self):
        self.state.unlock('vault password!',True);old=self.state.auth;dek=self.state.dek;self.state.change_password('another password!');self.assertNotEqual(self.state.auth,old);self.assertEqual(self.state.dek,dek)
        with self.transport.vault() as s:
            with self.assertRaises(VaultError) as rejected:Vault(s).authenticate(old)
            self.assertEqual(rejected.exception.status,0x6982);s.selected=s.command(1);self.assertEqual(parse_info(s.selected)['retries'],8);Vault(s).authenticate(self.state.auth)
        self.state.lock();self.state.unlock('another password!');self.assertEqual(self.state.dek,dek)
    def test_token_revocation_rotation_and_expiry(self):
        self.state.unlock('vault password!',True);old=self.state.auth
        self.state.unlock('vault password!');current=self.state.auth;self.assertNotEqual(old,current)
        with self.transport.vault() as s:
            with self.assertRaises(VaultError) as rejected:Vault(s).authenticate(old)
            self.assertEqual(rejected.exception.status,0x6982)
            with self.assertRaises(VaultError) as rejected:s.command(3,data=hmac.digest(old,b'revoke','sha256'))
            self.assertEqual(rejected.exception.status,0x6982);s.command(3,data=hmac.digest(current,b'revoke','sha256'));s.selected=s.command(1)
            with self.assertRaises(VaultError) as rejected:Vault(s).authenticate(current)
            self.assertEqual(rejected.exception.status,0x6982)
        for action in (lambda:self.lib.model_card_advance(300000),self.lib.model_card_reboot):
            self.state.unlock('vault password!');current=self.state.auth;action();self.lib.vault_poll()
            with self.transport.vault() as s:
                self.assertEqual(parse_info(s.selected)['retries'],8)
                with self.assertRaises(VaultError) as rejected:Vault(s).authenticate(current)
                self.assertEqual(rejected.exception.status,0x6982)
    def test_token_hard_expiry_despite_activity(self):
        self.state.unlock('vault password!',True);token=self.state.auth
        for _ in range(299):
            self.lib.model_card_advance(288000)
            with self.transport.vault() as s:Vault(s).authenticate(token)
        self.lib.model_card_advance(288000)
        with self.transport.vault() as s:
            with self.assertRaises(VaultError) as rejected:Vault(s).authenticate(token)
            self.assertEqual(rejected.exception.status,0x6982)
    def test_failed_password_revokes_token_without_unlocking(self):
        self.state.unlock('vault password!',True);token=self.state.auth
        with self.transport.vault() as s:
            with self.assertRaises(VaultError) as rejected:Vault(s).authenticate(bytes(32),password=True)
            self.assertEqual(rejected.exception.status,0x63c7)
            s.selected=s.command(1)
            with self.assertRaises(VaultError) as rejected:Vault(s).authenticate(token)
            self.assertEqual(rejected.exception.status,0x6982)
    def test_rejects_tampered_replayed_and_low_order_exchanges(self):
        self.state.unlock('vault password!',True)
        with self.transport.vault() as s:
            v=Vault(s);peer,key=v.exchange();credential,_=stretch('vault password!',v.info['salt']);request=peer+seal_transport(key,b'unlock',credential)
            for payload in (request[:-1]+bytes([request[-1]^1]),request,bytes(32)+request[32:]):
                with self.assertRaises(VaultError) as failure:s.command(0x11,data=payload)
                self.assertEqual(failure.exception.status,0x6982)
            s.selected=s.command(1)
            with self.assertRaises(VaultError) as failure:s.command(0x11,data=request)
            self.assertEqual(failure.exception.status,0x6982)
            s.selected=s.command(1)
            with self.assertRaises(VaultError) as failure:s.command(0x11,data=bytes(32)+request[32:])
            self.assertEqual(failure.exception.status,0x6982)
            s.selected=s.command(1);self.assertEqual(parse_info(s.selected)['retries'],8);Vault(s).authenticate(self.state.auth)
    def test_wrong_proofs_exhaust_persistent_retries(self):
        self.state.unlock('vault password!',True)
        for retries in range(7,-1,-1):
            with self.transport.vault() as s:
                with self.assertRaises(VaultError) as failure:Vault(s).authenticate(bytes(32),password=True)
                self.assertEqual(failure.exception.status,0x63c0|retries)
            self.lib.model_card_reboot()
        with self.transport.vault() as s:
            self.assertEqual(parse_info(s.selected)['retries'],0)
            with self.assertRaises(VaultError) as failure:Vault(s).authenticate(self.state.auth)
            self.assertEqual(failure.exception.status,0x6983)
    def test_all_256_maximum_records_fit_and_compact(self):
        self.state.unlock('vault password!',True)
        with self.transport.vault() as s:
            v=Vault(s);v.authenticate(self.state.auth)
            for slot in range(256):v.command(0x21,slot,b'\x00\x1c'+bytes([slot])*2046)
            for turn in range(60):v.command(0x21,turn,b'\x00\x1c'+bytes([255-turn])*2046)
        self.lib.model_card_reboot()
        with self.transport.vault() as s:
            v=Vault(s);self.assertEqual(v.info['bitmap'],b'\xff'*32);v.authenticate(stretch('vault password!',v.info['salt'])[0],password=True)
            for slot in (0,59,60,255):self.assertEqual(v.command(0x20,slot),b'\x00\x1c'+bytes([255-slot if slot<60 else slot])*2046)
    def test_idle_lock_uses_activity_and_not_polling(self):
        self.state.unlock('vault password!',True)
        with patch('vault_reference.time.monotonic',return_value=self.state.deadline+1):self.assertFalse(self.state.summary()['unlocked'])
    def test_vault_is_not_exposed_as_a_smartcard_application(self):
        with self.assertRaises(CardError) as failure:Session(Connection(self.lib),'openpgp').command(0xa4,4,0,bytes.fromhex('f0287644680101'))
        self.assertEqual(failure.exception.status,0x6a82)
    def test_session_is_bound_to_channel_and_expires_without_new_requests(self):
        self.state.unlock('vault password!',True)
        session=VaultSession(self.lib,0x28764468);v=Vault(session);v.authenticate(self.state.auth)
        other=VaultSession.__new__(VaultSession);other.lib=self.lib;other.cid=0x28764469
        with self.assertRaises(VaultError) as failure:other.command(1)
        self.assertEqual(failure.exception.status,0x6982);v.command(0x21,0,b'\x00\x1c'+b'x'*2046)
        self.lib.model_card_advance(300000);self.lib.vault_poll();self.assertEqual(ctypes.c_uint(self.lib.vault_next_ms()).value,0xffffffff)
        with self.assertRaises(VaultError):session.command(1)
    def test_card_selection_does_not_reset_vault_session(self):
        self.state.unlock('vault password!',True)
        with self.transport.vault() as s:
            v=Vault(s);v.authenticate(self.state.auth)
            with self.transport.card('oath') as card:card.command(0xa1)
            v.command(0x21,3,b'\x00\x1c'+b'x'*2046);self.assertEqual(v.command(0x20,3),b'\x00\x1c'+b'x'*2046)
    def test_hid_resynchronization_clears_only_its_vault_channel(self):
        with self.transport.vault() as s:
            self.lib.vault_channel_reset(s.cid+1);self.assertEqual(len(s.command(1)),126);self.lib.vault_channel_reset(s.cid)
            with self.assertRaises(VaultError):s.command(1)
            s.selected=s.command(0)

    def test_metadata_command_omits_encrypted_secret_and_links_preserve_it(self):
        self.state.unlock('vault password!',True);self.state.save({'type':'login','name':'Account','password':'private password','notes':'private notes'})
        self.assertNotIn('password',self.state.entries[0]);self.assertNotIn('notes',self.state.entries[0])
        with self.transport.vault() as s:
            channel=Vault(s);channel.authenticate(self.state.auth);full=channel.command(0x20,0);meta=channel.command(0x25,0);self.assertEqual(meta,full[2:2+int.from_bytes(full[:2],'big')]);self.assertLess(len(meta),len(full))
        row=dict(self.state.entries[0]);row['name']='Renamed';self.state.save(row,0);self.assertEqual(self.state.reveal(0)['password'],'private password');self.assertEqual(self.state.reveal(0)['notes'],'private notes');self.state.lock();self.state.unlock('vault password!');self.assertNotIn('password',self.state.entries[0])

    def test_unconfigured_open_does_not_initialize_flash(self):
        self.lib.model_vault_cut(0)
        try:
            with self.transport.vault() as session:self.assertFalse(parse_info(session.selected)['configured'])
        finally:self.lib.model_vault_cut(-1)
        self.state.unlock('vault password!',True);self.state.save({'type':'login','name':'Entry'});self.assertEqual(self.state.entries[0]['name'],'Entry')
