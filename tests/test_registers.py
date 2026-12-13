# SPDX-License-Identifier: GPL-3.0-or-later
import ctypes,unittest
from unittest.mock import patch
import test_crypto_service
from build_platform import build
class RegisterCryptoTests(test_crypto_service.CryptoServiceTests):
    @classmethod
    def setUpClass(cls):
        with patch.object(test_crypto_service,'build',return_value=build()):super().setUpClass()
    def setUp(self):self.lib.model_register_reset()
    def tearDown(self):self.assertEqual(self.lib.model_register_crypto_failed(),0)
class ClockRegisterTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):cls.lib=ctypes.CDLL(str(build()))
    def setUp(self):self.lib.model_register_reset()
    def test_pll_initialization_and_frequency_changes(self):
        self.assertEqual(self.lib.model_register_clock(),1);self.assertEqual(self.lib.model_register_get(0x600c0010)&8,0)
        for value in (240,160,80,240,80):self.assertEqual(self.lib.s3_cpu_set_mhz(value),1);self.assertEqual(self.lib.s3_cpu_mhz(),value)
        for value in (0,40,120,320):self.assertEqual(self.lib.s3_cpu_set_mhz(value),0)
    def test_frequency_changes_only_update_voltage_when_needed(self):
        self.assertEqual(self.lib.model_register_clock(),1);before=self.lib.model_register_analog_writes()
        for mhz in (80,160,160,80):self.assertEqual(self.lib.s3_cpu_set_mhz(mhz),1);self.assertEqual(self.lib.model_register_analog_writes(),before)
        self.assertEqual(self.lib.s3_cpu_set_mhz(240),1);self.assertEqual(self.lib.model_register_analog_writes(),before+2);self.assertEqual(self.lib.s3_cpu_set_mhz(160),1);self.assertEqual(self.lib.model_register_analog_writes(),before+4)
    def test_missing_pll_lock_rejects_startup(self):self.lib.model_register_lock(0);self.assertEqual(self.lib.model_register_clock(),0)
    def test_gpio_input_and_output_registers(self):
        self.lib.s3_gpio_input(4,1);config=self.lib.model_register_get(0x60009014);self.assertEqual(config&(1<<9|3<<7),1<<9|1<<8);self.lib.s3_gpio_output(21,1);self.assertEqual(self.lib.model_register_get(0x60004008),1<<21);self.assertEqual(self.lib.model_register_get(0x60004024),1<<21);self.lib.s3_gpio_write(21,0);self.assertEqual(self.lib.model_register_get(0x6000400c),1<<21)

class PeripheralRegisterTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):cls.lib=ctypes.CDLL(str(build()))
    def setUp(self):self.lib.model_register_reset()
    def test_efuse_bit_offsets_and_security_policy(self):
        word=(1<<4)|sum(1<<n for n in range(8,12))|sum(1<<n for n in range(23,27));fields=(15<<32)|(1<<42)|(1<<43)|(1<<52)|(1<<51)|(7<<82)|(8<<88)|(7<<92)|(2<<96)|(3<<100)|(1<<116)|(1<<118)|(1<<132)|(1<<133)|(1<<159);data=word|fields
        for n in range(5):self.lib.model_register_set(0x6000702c+4*n,(data>>(32*n))&0xffffffff)
        self.assertEqual(self.lib.s3_security_check(),1);self.lib.model_register_set(0x6000702c,word&~(1<<4));self.assertEqual(self.lib.s3_security_check(),1)
        self.lib.model_register_set(0x6000702c,word&~(1<<23));self.assertEqual(self.lib.s3_security_check(),0)
    def test_temperature_conversion_and_clock_shutdown(self):
        self.assertEqual(self.lib.s3_temperature(None),0)
        self.lib.model_register_temperature(150);value=ctypes.c_int32();self.assertEqual(self.lib.s3_temperature(ctypes.byref(value)),1);self.assertEqual(value.value,73150);self.assertEqual(self.lib.model_register_temperature_clock(),0)
    def test_touch_oneshot_completion_timeout_and_shutdown(self):
        self.assertEqual(self.lib.s3_touch_init(4),1);value=ctypes.c_uint32();self.assertEqual(self.lib.s3_touch_sample(ctypes.byref(value)),-1);self.lib.model_register_touch(14000,1<<4);self.assertEqual(self.lib.s3_touch_sample(ctypes.byref(value)),1);self.assertEqual(value.value,14000)
        self.assertEqual(self.lib.s3_touch_sample(ctypes.byref(value)),-1);self.lib.model_register_touch(0,1<<18);self.assertEqual(self.lib.s3_touch_sample(ctypes.byref(value)),0);self.lib.s3_touch_stop();self.assertEqual(self.lib.model_register_touch_clock(),0)
    def test_usb_phy_routes_vbus_and_id_inputs(self):
        for pin in (19,20):self.lib.model_register_set(0x60009004+4*pin,0x1a5)
        self.assertEqual(self.lib.s3_usb_phy_init(),1)
        self.assertEqual(self.lib.model_register_get(0x60039000)&0x7007f,0x60001)
        for pin in (19,20):self.assertEqual(self.lib.model_register_get(0x60009004+4*pin),0x1a5|3<<10)
        for index,level in [(58,0x38),(59,0x3c),(60,0x38),(61,0x38)]:self.assertEqual(self.lib.model_register_get(0x60004000+0x154+4*index),0x80|level)
    def test_led_transmission_and_clock_shutdown(self):
        self.assertEqual(self.lib.s3_led_init(21),1);self.assertEqual(self.lib.s3_led_write(0x123456,0),1);self.assertEqual(self.lib.model_register_get(0x60016864),0)

    def test_aes_timeout_clears_the_complete_output(self):
        self.lib.s3_aes.argtypes=[ctypes.c_uint,ctypes.c_int,ctypes.c_void_p,ctypes.c_uint,ctypes.c_void_p,ctypes.c_void_p,ctypes.c_size_t,ctypes.c_void_p]
        for bits in (128,256):
            for mode in range(1,7):
                with self.subTest(bits=bits,mode=mode):
                    self.lib.model_register_reset();self.lib.model_register_set(0x6003a04c,1);out=ctypes.create_string_buffer(b'G'*32,32);self.assertEqual(self.lib.s3_aes(mode,0,bytes(32),bits,bytes(16),bytes(32),32,out),0);self.assertEqual(out.raw,bytes(32));self.assertEqual(ctypes.c_int.in_dll(self.lib,'crypto_fault').value,1)

    def test_crypto_register_cleanup_remains_available_after_a_fault(self):
        regions=[(0x6003a000,16),(0x6003a050,4),(0x6003b040,16),(0x6003b080,32),(0x6003c000,512)]
        for base,words in regions:
            for i in range(words):self.lib.model_register_set(base+4*i,0x87654321)
        ctypes.c_int.in_dll(self.lib,'crypto_fault').value=1;self.lib.s3_crypto_cleanup()
        for base,words in regions:
            for i in range(words):self.assertEqual(self.lib.model_register_get(base+4*i),0)

    def test_entropy_restarts_adc_and_restores_idle_clocks(self):
        self.lib.model_register_set(0x600c0020,1<<28);buffer=(ctypes.c_uint8*192)()
        for _ in range(2):self.assertEqual(self.lib.s3_entropy(buffer,192),1);self.assertEqual(self.lib.model_register_entropy_running(),1)

    def test_entropy_output_does_not_exceed_s3_sampling_rate(self):
        self.lib.model_register_time.restype=ctypes.c_uint64;buffer=(ctypes.c_uint8*32)();before=self.lib.model_register_time();self.assertEqual(self.lib.s3_entropy(buffer,32),1);self.assertGreaterEqual(self.lib.model_register_time()-before,50+8*23)
