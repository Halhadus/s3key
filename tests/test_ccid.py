# SPDX-License-Identifier: GPL-3.0-or-later
import ctypes,struct,subprocess,unittest
from build_host import ROOT
from config import BUILD
class CcidTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        out=BUILD/'host/libccid.so';out.parent.mkdir(parents=True,exist_ok=True);subprocess.run(['cc','-std=c11','-fsanitize=undefined','-DHOST_TEST','-shared','-fPIC','-Wl,-Bsymbolic','-I'+str(ROOT/'source'),*[str(ROOT/p) for p in ('source/codec.c','source/ccid.c','tests/ccid_model.c')],'-o',str(out)],check=True);cls.lib=ctypes.CDLL(str(out))
    def packets(self):
        result=[]
        for i in range(self.lib.model_count()):
            out=ctypes.create_string_buffer(2128);n=self.lib.model_packet(i,out);result.append(out.raw[:n])
        return result
    def send(self,command,data=b'',slot=0,seq=7,params=b'\0\0\0'):
        packet=bytes([command])+struct.pack('<I',len(data))+bytes([slot,seq])+params+data
        for at in range(0,len(packet),64):self.lib.ccid_receive(packet[at:at+64],len(packet[at:at+64]))
        self.lib.ccid_poll();return self.packets()[-1]
    def setUp(self):self.lib.model_starting(0);self.lib.ccid_reset();self.lib.model_clear()
    def select(self):
        self.assertEqual(self.send(0x62)[10:],bytes.fromhex('3b8980018057597562694b6579af'));self.assertEqual(self.send(0x6f,bytes.fromhex('00a4040008a0000006472f0001'))[10:],b'U2F_V2\x90\0');self.lib.model_clear()
    def test_activation_selection_extended_and_chained_fido(self):
        self.select();payload=bytes(range(256))*7
        request=b'\x80\x10\0\0\0'+len(payload).to_bytes(2,'big')+payload+b'\0\0';self.assertEqual(self.send(0x6f,request)[10:],payload+b'\x90\0')
        self.assertEqual(self.send(0x6f,b'\x90\x10\0\0\x02ab')[10:],b'\x90\0');self.assertEqual(self.send(0x6f,b'\x80\x10\0\0\x02cd')[10:],b'abcd\x90\0')
    def test_short_le_and_get_response(self):
        self.select();data=bytes(range(250));first=b'\x90\x10\0\0'+bytes([len(data)])+data;self.assertEqual(self.send(0x6f,first)[10:],b'\x90\0');rest=b'hello';reply=self.send(0x6f,b'\x80\x10\0\0'+bytes([len(rest)])+rest+b'\x20')[10:];self.assertEqual(reply[:-2],(data+rest)[:32]);self.assertEqual(reply[-2],0x61);result=reply[:-2]
        while reply[-2]==0x61:reply=self.send(0x6f,b'\0\xc0\0\0\x20')[10:];result+=reply[:-2]
        self.assertEqual(reply[-2:],b'\x90\0');self.assertEqual(result,data+rest);self.assertEqual(self.send(0x6f,b'\0\xc0\0\0\0')[10:],b'\x6a\x86')
    def test_slot_and_apdu_errors_busy_and_unknown_command(self):
        self.assertEqual(self.send(0x65,slot=1)[7:9],b'\x41\x05');self.assertEqual(self.send(0x77)[7:9],b'\x41\0');self.lib.model_busy(1);self.assertEqual(self.send(0x65)[7:9],b'\x41\xe0');self.lib.model_busy(0);self.select();self.assertEqual(self.send(0x6f,b'\x80\x10\0\0\x03x')[10:],b'\x67\0')
    def test_status_poll_does_not_switch_ctap_channel(self):
        self.assertEqual(self.send(0x65)[7:9],b"\x01\x00");self.assertEqual(self.lib.model_channel_switches(),0);self.send(0x62);self.assertEqual(self.lib.model_channel_switches(),1);self.send(0x65);self.assertEqual(self.lib.model_channel_switches(),1);self.send(0x6f,b"\0\xa4\x04\0\x08\xa0\0\0\x06\x47\x2f\0\x01");self.assertEqual(self.lib.model_channel_switches(),2)
    def test_busy_time_extension_retries_before_the_next_period(self):
        self.select();self.lib.model_keepalive_failures(1);start=self.lib.ticks();reply=self.send(0x6f,b'\x80\x10\0\0\x01\xfe');packets=self.packets();extensions=[i for i,p in enumerate(packets) if p[7]&0x80];self.assertEqual(reply[10:],b'\0\x90\0');self.assertTrue(extensions);self.assertEqual(self.lib.model_packet_time(extensions[0])-start,101)
    def test_time_extension_and_abort(self):
        self.select();self.lib.model_abort(7);reply=self.send(0x6f,b'\x80\x10\0\0\x01\xfe');self.assertEqual(reply[7:9],b'\x40\xff');self.assertTrue(any(p[7]&0x80 for p in self.packets()))
    def test_partial_timeout_oversize_and_parameter_validation(self):
        self.lib.ccid_receive(b'\x6f\x10\0\0\0',5);self.lib.model_advance(1001);self.lib.ccid_poll();self.assertEqual(self.send(0x65)[7],1);self.send(0x62);self.assertEqual(self.send(0x61,bytes(7),params=b'\x01\0\0')[8],7);self.assertEqual(self.send(0x6c)[9],1)
    def test_startup_defers_apdu_and_sends_time_extension(self):
        self.lib.model_starting(1);self.send(0x62);self.lib.model_clear();payload=bytes.fromhex('00a4040008a0000006472f0001');packet=b'\x6f'+struct.pack('<I',len(payload))+b'\0\x07\0\0\0'+payload;self.lib.ccid_receive(packet,len(packet));self.lib.ccid_poll();self.assertEqual(self.packets(),[]);self.assertEqual(self.lib.ccid_next_ms(),100);self.lib.model_advance(100);self.lib.ccid_poll();self.assertEqual(self.packets()[-1][6:9],b'\x07\x80\x01');self.assertEqual(self.lib.model_channel_switches(),0);self.lib.model_starting(0);self.lib.ccid_poll();self.assertEqual(self.packets()[-1][10:],b'U2F_V2\x90\0')
    def test_startup_queued_abort_and_disconnect(self):
        self.lib.model_starting(1);self.send(0x62);self.lib.model_clear();payload=bytes.fromhex('00a4040008a0000006472f0001');packet=b'\x6f'+struct.pack('<I',len(payload))+b'\0\x07\0\0\0'+payload;self.lib.ccid_receive(packet,len(packet));self.lib.ccid_poll();self.lib.ccid_abort(0,7);self.lib.ccid_poll();self.assertEqual(self.packets()[-1][7:9],b'\x40\xff');self.assertEqual(self.lib.model_channel_switches(),0);self.lib.model_clear();self.lib.ccid_receive(packet,len(packet));self.lib.ccid_poll();self.lib.ccid_reset();self.lib.model_starting(0);self.lib.ccid_poll();self.assertEqual(self.packets(),[])
