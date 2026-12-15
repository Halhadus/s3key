# SPDX-License-Identifier: GPL-3.0-or-later
import ctypes,struct,subprocess,unittest
from config import ROOT,BUILD,workspace_init
class UsbCoreTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        workspace_init();out=BUILD/'host';out.mkdir(exist_ok=True);path=out/'libusb_core.so';sources=['source/'+name+'.c' for name in ('usb','usb_device','usb_hid')]+['source/ccid_usb.c','source/codec.c','tests/usb_core_model.c'];subprocess.run(['cc','-std=gnu17','-O1','-g','-shared','-fPIC','-Wl,-Bsymbolic','-Wl,--no-undefined','-fno-strict-aliasing','-fsanitize=undefined',*['-I'+str(ROOT/name) for name in ('source','third_party/tinycrypt/include')],*[str(ROOT/name) for name in sources],'-o',str(path)],check=True);cls.lib=ctypes.CDLL(str(path));cls.lib.tud_hid_n_report.argtypes=[ctypes.c_uint8,ctypes.c_uint8,ctypes.c_void_p,ctypes.c_uint16];cls.lib.tud_hid_n_report.restype=ctypes.c_bool;cls.lib.tud_hid_n_ready.argtypes=[ctypes.c_uint8];cls.lib.tud_hid_n_ready.restype=ctypes.c_bool
    def setUp(self):self.lib.model_core_init();self.assertEqual(self.lib.model_core_state(6),0)
    def control(self,kind,request,value=0,index=0,length=0):
        self.lib.model_core_setup(struct.pack('<BBHHH',kind,request,value,index,length));result=bytearray();buffer=ctypes.create_string_buffer(256)
        for _ in range(10):
            if self.lib.model_core_pending(0x80):
                size=self.lib.model_core_read(0x80,buffer);result.extend(buffer.raw[:size]);self.assertEqual(self.lib.model_core_complete(0x80,None,size),1)
            elif self.lib.model_core_pending(0):self.assertEqual(self.lib.model_core_complete(0,b'',0),1);break
            else:break
        else:self.fail('Control transfer did not finish')
        return bytes(result)
    def configured(self):self.control(0,5,7);self.control(0,9,1);self.assertEqual(self.lib.model_core_state(0),1)
    def test_device_and_composite_configuration_descriptors(self):
        device=self.control(0x80,6,0x100,length=18);self.assertEqual(len(device),18);self.assertEqual(struct.unpack_from('<HH',device,8),(0xcafe,0x2876));config=self.control(0x80,6,0x200,length=255);self.assertEqual(len(config),int.from_bytes(config[2:4],'little'));self.assertEqual(config[4],2)
    def test_enumeration_hid_and_ccid_receive(self):
        self.configured();self.assertEqual(self.lib.model_core_state(3),7);self.assertEqual(self.lib.model_core_state(4),6)
        for ep,payload,kind in ((1,bytes(range(64)),1),(2,b'CCID command',2)):
            self.assertEqual(self.lib.model_core_complete(ep,payload,len(payload)),1);out=ctypes.create_string_buffer(64);size=self.lib.model_core_received(out);self.assertEqual(out.raw[:size],payload);self.assertEqual(self.lib.model_core_state(5),kind);self.assertTrue(self.lib.model_core_pending(ep))
    def test_hid_report_bounds_preserve_endpoint_availability(self):
        self.configured();self.assertFalse(self.lib.tud_hid_n_ready(1));self.assertFalse(self.lib.tud_hid_n_report(0,0,bytes(65),65));self.assertFalse(self.lib.tud_hid_n_report(0,1,bytes(64),64));self.assertFalse(self.lib.tud_hid_n_report(0,0,None,1));payload=bytes(range(64));self.assertTrue(self.lib.hid_send(payload));out=ctypes.create_string_buffer(64);self.assertEqual(self.lib.model_core_read(0x81,out),64);self.assertEqual(out.raw,payload);self.assertTrue(self.lib.model_core_complete(0x81,None,64));self.assertTrue(self.lib.hid_send(payload))
    def test_ccid_transmit_completion_and_suspend_resume(self):
        self.configured();payload=b'CCID response';self.assertTrue(self.lib.ccid_send(payload,len(payload)));out=ctypes.create_string_buffer(64);self.assertEqual(self.lib.model_core_read(0x82,out),len(payload));self.assertEqual(out.raw[:len(payload)],payload);self.assertTrue(self.lib.model_core_complete(0x82,None,len(payload)));self.lib.model_core_signal(5);self.assertEqual(self.lib.transport_mounted(),0);self.assertEqual(self.lib.model_core_state(1),1);self.lib.model_core_signal(6);self.assertEqual(self.lib.transport_mounted(),1)

    def test_usb_time_uses_the_platform_clock(self):self.assertEqual(self.lib.tusb_time_millis_api(),123456)
    def test_hid_initial_arm_failure_rejects_configuration(self):
        self.lib.model_core_reject(1);self.control(0,9,1);self.assertEqual(self.lib.model_core_state(0),0);self.assertTrue(self.lib.model_core_stalled(0));self.assertTrue(self.lib.model_core_stalled(0x80))
    def test_failed_control_data_does_not_acknowledge_success(self):
        self.lib.model_core_setup(struct.pack("<BBHHH",0x80,6,0x100,0,18));self.assertTrue(self.lib.model_core_pending(0x80));self.assertTrue(self.lib.model_core_fail(0x80));self.assertFalse(self.lib.model_core_pending(0))
    def test_endpoint_lock_contention_returns_without_claiming(self):
        self.lib.tu_edpt_claim.argtypes=[ctypes.POINTER(ctypes.c_uint8),ctypes.c_void_p];self.lib.tu_edpt_claim.restype=ctypes.c_bool;state=ctypes.c_uint8(0);mutex=ctypes.c_bool(True);self.assertFalse(self.lib.tu_edpt_claim(ctypes.byref(state),ctypes.byref(mutex)));self.assertEqual(state.value,0);mutex.value=False;self.assertTrue(self.lib.tu_edpt_claim(ctypes.byref(state),ctypes.byref(mutex)));self.assertNotEqual(state.value,0);self.assertFalse(mutex.value)
    def test_only_supported_full_speed_endpoint_descriptors_are_accepted(self):
        self.lib.tu_edpt_validate.argtypes=[ctypes.c_void_p,ctypes.c_int];self.lib.tu_edpt_validate.restype=ctypes.c_bool
        for transfer,size,speed,expected in ((2,8,0,True),(2,64,0,True),(2,12,0,False),(3,1,0,True),(3,64,0,True),(3,65,0,False),(1,64,0,False),(0,64,0,False),(2,64,2,False)):
            self.assertEqual(self.lib.tu_edpt_validate(struct.pack('<BBBBHB',7,5,0x81,transfer,size,1),speed),expected)
