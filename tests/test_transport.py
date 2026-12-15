# SPDX-License-Identifier: GPL-3.0-or-later
import ctypes,struct,subprocess,unittest
from build_host import ROOT
from config import BUILD
class TransportTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        out=BUILD/'host/libtransport.so';out.parent.mkdir(parents=True,exist_ok=True);subprocess.run(['cc','-std=c11','-DHOST_TEST','-shared','-fPIC','-Wl,-Bsymbolic','-I'+str(ROOT/'source'),str(ROOT/'source/codec.c'),str(ROOT/'source/transport.c'),str(ROOT/'tests/transport_model.c'),'-o',str(out)],check=True);cls.lib=ctypes.CDLL(str(out))
    def frames(self,cid,cmd,data=b''):
        result=[struct.pack('>IBH',cid,cmd,len(data))+data[:57]];data=data[57:];seq=0
        while data:result.append(struct.pack('>IB',cid,seq)+data[:59]);data=data[59:];seq+=1
        return [p.ljust(64,b'\0') for p in result]
    def send(self,cid,cmd,data=b''):
        for packet in self.frames(cid,cmd,data):self.lib.hid_receive(packet)
        self.lib.hid_poll()
    def packets(self):
        result=[]
        for i in range(self.lib.model_count()):b=ctypes.create_string_buffer(64);self.lib.model_packet(i,b);result.append(b.raw)
        return result
    def setUp(self):
        self.lib.model_starting(0);self.lib.hid_reset();self.lib.model_clear();self.send(0xffffffff,0x86,b'12345678');reply=self.packets()[0];self.cid=int.from_bytes(reply[15:19],'big');self.assertEqual(reply[7:15],b'12345678');self.lib.model_clear()
    def test_startup_defers_application_commands_but_not_health(self):
        self.lib.model_starting(1);self.send(self.cid,0xc0,b'\0');self.assertEqual(self.packets()[-1][7],0);self.lib.model_clear();self.send(self.cid,0x90,b'\x04');self.assertEqual(self.packets()[-1][7:9],b'\0\x04');self.lib.model_clear()
        for command,payload,expected in ((0xc1,b'\x01',b'\x90\0\x01'),(0x90,b'\x0a',b'\0\x0a'),(0x83,b'ab',b'ab'),(0xc0,b'\x01',b'\0')):
            self.lib.model_starting(1);self.lib.model_clear();before=self.lib.model_channel_switches();self.send(self.cid,command,payload);self.assertEqual(self.packets(),[]);self.assertEqual(self.lib.transport_next_ms(),100);self.lib.model_advance(100);self.lib.hid_poll();self.assertEqual(self.packets()[-1][4:8],b'\xbb\0\x01\x01');self.assertEqual(self.lib.model_channel_switches(),before);self.lib.model_starting(0);self.lib.hid_poll();self.assertEqual(self.packets()[-1][4],command);self.assertEqual(self.packets()[-1][7:7+len(expected)],expected)
    def test_startup_queued_cancel_and_disconnect_do_not_execute(self):
        self.lib.model_starting(1);self.send(self.cid,0x90,b'\x0a');before=self.lib.model_channel_switches();self.send(self.cid,0x91);self.assertEqual(self.packets()[-1][7],0x2d);self.assertEqual(self.lib.model_channel_switches(),before);self.lib.model_clear();self.send(self.cid,0xc1,b'\x01');self.lib.hid_reset();self.lib.model_starting(0);self.lib.hid_poll();self.assertEqual(self.packets(),[])
    def test_fragmented_ping_maximum_and_cbor(self):
        data=bytes(range(256))*16;self.send(self.cid,0x81,data);packets=self.packets();actual=packets[0][7:]+b''.join(p[5:] for p in packets[1:]);self.assertEqual(actual[:len(data)],data);self.assertEqual(packets[0][4:7],b'\x81\x10\x00')
        self.lib.model_clear();self.send(self.cid,0x90,b'\x04');self.assertEqual(self.packets()[0][7:9],b'\0\x04')
    def test_vault_vendor_command_uses_hid_and_preserves_large_records(self):
        data=b'\x21\xff'+bytes(range(256))*8+bytes(36);self.send(self.cid,0xc1,data);packets=self.packets();self.assertEqual(packets[0][4],0xc1);actual=packets[0][7:]+b''.join(p[5:] for p in packets[1:]);self.assertEqual(actual[:len(data)+2],b'\x90\0'+data)
    def test_vault_cancel_and_processing_keepalive(self):
        self.lib.model_cancel(self.cid);self.send(self.cid,0xc1,b'\xfe');self.assertEqual(self.packets()[-1][7:9],b'\x69\x85');self.lib.model_clear();self.send(self.cid,0xc1,b'\xfe');self.assertTrue(any(p[4]==0xbb and p[7]==1 for p in self.packets()))
    def test_hid_message_above_4096_is_rejected_at_header(self):
        packet=struct.pack('>IBH',self.cid,0x81,4097).ljust(64,b'\0');self.lib.hid_receive(packet);self.assertEqual(self.packets()[-1][4],0xbf);self.assertEqual(self.packets()[-1][7],3)
    def test_sequence_error_and_receive_timeout(self):
        frames=self.frames(self.cid,0x81,bytes(100));self.lib.hid_receive(frames[0]);bad=bytearray(frames[1]);bad[4]=1;self.lib.hid_receive(bytes(bad));self.assertEqual(self.packets()[-1][4],0xbf);self.assertEqual(self.packets()[-1][7],4)
        self.lib.model_clear();self.lib.hid_receive(frames[0]);self.lib.model_advance(751);self.lib.hid_poll();self.assertEqual(self.packets()[-1][7],5)
    def test_idle_wait_tracks_partial_message_deadline(self):
        self.assertEqual(ctypes.c_uint(self.lib.transport_next_ms()).value,0xffffffff);self.lib.hid_receive(self.frames(self.cid,0x81,bytes(100))[0]);self.assertEqual(self.lib.transport_next_ms(),751);self.lib.model_advance(750);self.assertEqual(self.lib.transport_next_ms(),1);self.lib.model_advance(1);self.assertEqual(self.lib.transport_next_ms(),0);self.lib.hid_poll();self.assertEqual(ctypes.c_uint(self.lib.transport_next_ms()).value,0xffffffff)
    def test_cancel_and_keepalive_during_execution(self):
        self.lib.model_cancel(self.cid);self.send(self.cid,0x90,b'\xfe');self.assertEqual(self.packets()[-1][7],0x2d)
        self.lib.model_clear();self.send(self.cid,0x90,b'\xfe');self.assertTrue(any(p[4]==0xbb and p[7]==1 for p in self.packets()))
    def test_keepalive_status_changes_are_sent_without_waiting_for_the_period(self):
        self.send(self.cid,0x90,b'\xfd');packets=self.packets();keep=[(i,p[7]) for i,p in enumerate(packets) if p[4]==0xbb];self.assertEqual([status for _,status in keep[:2]],[2,1]);times=[self.lib.model_packet_time(i) for i,_ in keep];self.assertLess(times[1]-times[0],100);self.assertTrue(all(b-a<=100 for a,b in zip(times[1:],times[2:])));self.assertEqual(packets[-1][4:8],b'\x90\0\x01\0')
    def test_busy_keepalive_endpoint_retries_the_unsent_status(self):
        self.lib.model_keepalive_failures(1);self.send(self.cid,0x90,b'\xfc');packets=self.packets();self.assertEqual([p[7] for p in packets if p[4]==0xbb],[2,1]);self.assertEqual(packets[-1][7],0)
    def test_response_backpressure_does_not_send_keepalive_after_response_starts(self):
        self.lib.model_slow_response(250);self.send(self.cid,0x90,b'\x04');self.assertEqual([p[4] for p in self.packets()],[0x90]);self.assertEqual(self.packets()[0][7:9],b'\0\x04')
    def test_unknown_channel_and_channel_busy(self):
        self.send(0,0x81,b'x');self.assertEqual(self.packets()[-1][7],0x0b);self.lib.model_clear();first=self.frames(self.cid,0x81,bytes(100))[0];self.lib.hid_receive(first);self.send(0xffffffff,0x86,b'abcdefgh');self.assertEqual(self.packets()[-1][7],6)

    def test_wink_and_cross_transport_serialization(self):
        before=self.lib.model_winks();self.send(self.cid,0x88);self.assertEqual(self.lib.model_winks(),before+1);self.assertEqual(self.packets()[-1][4:7],b'\x88\0\0');self.lib.model_clear();self.assertEqual(self.lib.transport_external_begin(1),1);self.send(self.cid,0x81,b'busy');self.assertEqual(self.packets()[-1][7],6);self.lib.transport_external_cancel();self.assertEqual(self.lib.operation_cancelled(),1);self.lib.transport_external_end();self.assertEqual(self.lib.usb_is_executing(),0);self.lib.model_clear();self.lib.hid_receive(self.frames(self.cid,0x81,bytes(100))[0]);self.assertEqual(self.lib.transport_external_begin(1),0)

    def test_status_ownership_preserves_ctap_channel(self):
        self.send(self.cid,0x90,b"\x04");before=self.lib.model_channel_switches();self.assertEqual(self.lib.transport_external_begin(0),1);self.lib.transport_external_end();self.assertEqual(self.lib.model_channel_switches(),before);self.assertEqual(self.lib.transport_external_begin(1),1);self.lib.transport_external_end();self.assertEqual(self.lib.model_channel_switches(),before+1)
    def test_pending_application_cancel_does_not_load_writable_storage(self):
        before=self.lib.model_storage_loads();self.lib.model_application_ready(0)
        try:
            self.lib.model_cancel(self.cid);self.send(self.cid,0x90,b'\xfe');self.assertEqual(self.packets()[-1][7],0x2d);self.assertEqual(self.lib.model_storage_loads(),before)
        finally:self.lib.model_application_ready(1)
    def test_pending_application_deferred_reset_does_not_load_writable_storage(self):
        before=self.lib.model_storage_loads();self.lib.model_application_ready(0)
        try:
            self.assertEqual(self.lib.transport_external_begin(1),1);self.lib.hid_reset();self.lib.transport_external_end();self.assertEqual(self.lib.model_storage_loads(),before)
        finally:self.lib.model_application_ready(1)

class TransportPowerTests(TransportTests):
    @classmethod
    def setUpClass(cls):
        from config import workspace_init
        workspace_init();out=BUILD/'host/libtransport-power.so';out.parent.mkdir(parents=True,exist_ok=True);subprocess.run(['cc','-std=c11','-shared','-fPIC','-Wl,-Bsymbolic','-Wl,--no-undefined','-fsanitize=undefined','-I'+str(ROOT/'source'),str(ROOT/'source/codec.c'),str(ROOT/'source/transport.c'),str(ROOT/'tests/transport_model.c'),'-o',str(out)],check=True);cls.lib=ctypes.CDLL(str(out))
    def test_hid_cleanup_retains_ownership_without_servicing_new_requests(self):
        self.send(self.cid,0x90,b'\x04');self.assertEqual(self.lib.model_cleanup_owner(),1);self.assertEqual(self.lib.model_cleanup_services(),0)
    def test_card_cleanup_retains_ownership_without_servicing_new_requests(self):
        self.assertEqual(self.lib.transport_external_begin(1),1);self.lib.transport_external_end();self.assertEqual(self.lib.model_cleanup_owner(),2);self.assertEqual(self.lib.model_cleanup_services(),0);self.assertEqual(self.lib.usb_is_executing(),0)
    def test_status_requests_stay_at_idle_frequency(self):
        for command,payload in ((0x90,b'\x04'),(0xc0,b'\x00')):
            self.send(self.cid,command,payload);self.assertEqual(self.lib.model_command_power(),0);self.assertEqual(self.lib.power_is_active(),0)
    def test_protocol_work_boosts_only_until_request_completion(self):
        for command,payload in ((0x90,b'\x01'),(0xc0,b'\x01'),(0xc1,b'\x00\x00'),(0x83,b'\x00')):
            self.send(self.cid,command,payload);self.assertEqual(self.lib.model_command_power(),1);self.assertEqual(self.lib.power_is_active(),0)
    def test_card_ownership_boosts_and_release_restores_idle(self):
        self.assertEqual(self.lib.transport_external_begin(1),1);self.assertEqual(self.lib.power_is_active(),1);self.lib.transport_external_end();self.assertEqual(self.lib.power_is_active(),0)
