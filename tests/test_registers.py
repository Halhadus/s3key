# SPDX-License-Identifier: GPL-3.0-or-later
import ctypes,unittest
from unittest.mock import patch
import test_crypto_service
from build_platform import build
class RegisterCryptoTests(test_crypto_service.CryptoServiceTests):
    @classmethod
    def setUpClass(cls):
        with patch.object(test_crypto_service,'build',return_value=build()):super().setUpClass()
    def setUp(self):self.lib.model_register_reset();self.lib.s3_memory_protect.argtypes=[ctypes.c_void_p,ctypes.c_void_p]
    def tearDown(self):self.assertEqual(self.lib.model_register_crypto_failed(),0)
class ClockRegisterTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):cls.lib=ctypes.CDLL(str(build()))
    def setUp(self):self.lib.model_register_reset();self.lib.s3_memory_protect.argtypes=[ctypes.c_void_p,ctypes.c_void_p]
    def test_pll_initialization_and_frequency_changes(self):
        self.assertEqual(self.lib.model_register_clock(),1);self.assertEqual(self.lib.model_register_get(0x600c0010)&8,0)
        for value in (240,160,80,240,80):self.assertEqual(self.lib.s3_cpu_set_mhz(value),1);self.assertEqual(self.lib.s3_cpu_mhz(),value)
        for value in (0,40,120,320):self.assertEqual(self.lib.s3_cpu_set_mhz(value),0)
    def test_frequency_changes_only_update_voltage_when_needed(self):
        self.assertEqual(self.lib.model_register_clock(),1);before=self.lib.model_register_analog_writes()
        for mhz in (80,160,160,80):self.assertEqual(self.lib.s3_cpu_set_mhz(mhz),1);self.assertEqual(self.lib.model_register_analog_writes(),before)
        self.assertEqual(self.lib.s3_cpu_set_mhz(240),1);self.assertEqual(self.lib.model_register_analog_writes(),before+2);self.assertEqual(self.lib.s3_cpu_set_mhz(160),1);self.assertEqual(self.lib.model_register_analog_writes(),before+4)
    def test_missing_pll_lock_rejects_startup(self):self.lib.model_register_lock(0);self.assertEqual(self.lib.model_register_clock(),0)
    def test_glitch_reset_survives_intentional_frequency_changes(self):
        self.assertEqual(self.lib.model_register_clock(),1);mask=1<<20
        for mhz in (80,240,160,80):self.assertEqual(self.lib.s3_cpu_set_mhz(mhz),1);self.assertEqual(self.lib.model_register_get(0x60008034)&mask,mask)
        self.lib.model_register_set(0x60008034,self.lib.model_register_get(0x60008034)&~mask);self.assertEqual(self.lib.s3_cpu_set_mhz(240),1);self.assertEqual(self.lib.model_register_get(0x60008034)&mask,0)
    def test_idle_initialization_releases_forced_memory_clocks(self):
        for address in (0x600260a8,0x600c412c,0x600c4008,0x600c4068,0x600030e8,0x600020e8):self.lib.model_register_set(address,0x3fff)
        self.assertEqual(self.lib.model_register_clock(),1);self.assertEqual(self.lib.model_register_get(0x600260a8),0)
        for address in (0x600c412c,0x600c4008,0x600c4068,0x600030e8,0x600020e8):self.assertEqual(self.lib.model_register_get(address),0x3ffe)
    def test_idle_initialization_powers_down_radio_and_adc(self):
        self.lib.model_register_set(0x60008090,(1<<18)|(1<<12));self.lib.model_register_set(0x60008094,(1<<29)|(1<<23));self.lib.model_register_set(0x60008074,(1<<26)|(1<<10));self.lib.model_register_set(0x60008034,(1<<26)|(1<<18));self.lib.model_register_set(0x60008084,(1<<31)|(1<<29));self.lib.model_register_set(0x60008904,1<<30)
        self.lib.esp_rom_regi2c_write(0x6d,1,13,12);self.assertEqual(self.lib.model_register_clock(),1)
        self.assertEqual(self.lib.model_register_get(0x60008090)&((1<<18)|(1<<12)|(1<<17)),1<<17);self.assertEqual(self.lib.model_register_get(0x60008094)&((1<<29)|(1<<23)|(1<<28)),1<<28)
        self.assertEqual(self.lib.model_register_get(0x60008074)&((1<<26)|(1<<10)),0);self.assertEqual(self.lib.model_register_get(0x60008034)&((1<<26)|(1<<18)),0);self.assertEqual(self.lib.model_register_get(0x60008084)&((1<<31)|(1<<29)|(1<<28)),1<<28);self.assertEqual(self.lib.model_register_get(0x60008904)&(1<<30),0);self.assertEqual(self.lib.model_register_get(0x6000883c)>>29&3,2)
        self.assertEqual(self.lib.model_register_analog(0x6d,13)&12,0)
    def test_factory_bandgap_calibration_is_applied_without_recalibration(self):
        self.lib.model_register_set(0x6000706c,1|(173<<13));self.assertEqual(self.lib.model_register_clock(),1);self.assertEqual(self.lib.model_register_analog(0x61,6),173);self.assertEqual(self.lib.model_register_analog(0x61,5)&64,64);self.assertEqual(self.lib.model_register_ocode_runs(),0)
    def test_bandgap_self_calibration_runs_on_xtal_with_pll_off(self):
        self.lib.model_register_set(0x60008034,1<<20);self.assertEqual(self.lib.model_register_clock(),1);self.assertEqual(self.lib.model_register_ocode_runs(),1);self.assertEqual(self.lib.model_register_ocode_pll_active(),0);self.assertEqual(self.lib.model_register_ocode_clock_unsafe(),0);self.assertEqual(self.lib.model_register_get(0x60008034)&(1<<20),1<<20);self.assertEqual(self.lib.s3_cpu_mhz(),80)
    def test_bandgap_self_calibration_timeout_is_bounded(self):
        self.lib.model_register_time.restype=ctypes.c_uint64;self.lib.model_register_ocode(0);before=self.lib.model_register_time();self.assertEqual(self.lib.model_register_clock(),1);elapsed=self.lib.model_register_time()-before;self.assertGreaterEqual(elapsed,10000);self.assertLess(elapsed,12000);self.assertEqual(self.lib.s3_cpu_mhz(),80)
    def test_gpio_input_and_output_registers(self):
        self.lib.s3_gpio_input(4,1);config=self.lib.model_register_get(0x60009014);self.assertEqual(config&(1<<15|1<<9|3<<7),1<<15|1<<9|1<<8);self.lib.s3_gpio_output(21,1);self.assertEqual(self.lib.model_register_get(0x60004008),1<<21);self.assertEqual(self.lib.model_register_get(0x60004024),1<<21);self.lib.s3_gpio_write(21,0);self.assertEqual(self.lib.model_register_get(0x6000400c),1<<21)

class PeripheralRegisterTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):cls.lib=ctypes.CDLL(str(build()))
    def setUp(self):self.lib.model_register_reset();self.lib.s3_memory_protect.argtypes=[ctypes.c_void_p,ctypes.c_void_p]
    def test_efuse_bit_offsets_and_security_policy(self):
        word=(1<<4)|sum(1<<n for n in range(8,12))|sum(1<<n for n in range(23,27));fields=(15<<32)|(1<<42)|(1<<43)|(1<<52)|(1<<51)|(7<<82)|(8<<88)|(7<<92)|(2<<96)|(3<<100)|(1<<116)|(1<<118)|(1<<132)|(1<<133)|(1<<159);data=word|fields
        for n in range(5):self.lib.model_register_set(0x6000702c+4*n,(data>>(32*n))&0xffffffff)
        self.assertEqual(self.lib.s3_security_check(),1);self.lib.model_register_set(0x6000702c,word&~(1<<4));self.assertEqual(self.lib.s3_security_check(),1)
        self.lib.model_register_set(0x6000702c,word&~(1<<23));self.assertEqual(self.lib.s3_security_check(),0)
    def test_temperature_conversion_and_clock_shutdown(self):
        self.assertEqual(self.lib.s3_temperature(None),0)
        self.lib.model_register_temperature(150);value=ctypes.c_int32();self.assertEqual(self.lib.s3_temperature(ctypes.byref(value)),1);self.assertEqual(value.value,73150);self.assertEqual(self.lib.model_register_temperature_clock(),0)
    def test_temperature_warmup_and_failed_sample_shutdown(self):
        self.lib.model_register_temperature_settle.restype=ctypes.c_uint64;self.lib.model_register_temperature(150);value=ctypes.c_int32();self.assertEqual(self.lib.s3_temperature(ctypes.byref(value)),1);self.assertGreaterEqual(self.lib.model_register_temperature_settle(),300)
        self.lib.model_register_temperature_ready(0);self.assertEqual(self.lib.s3_temperature(ctypes.byref(value)),0);self.assertEqual(self.lib.model_register_temperature_clock(),0);self.assertEqual(self.lib.model_register_get(0x60008850)&((1<<22)|(1<<23)|(1<<24)),0);self.assertEqual(self.lib.model_register_get(0x60008854)&(3<<12),0);self.assertEqual(self.lib.model_register_get(0x6000e048)&(1<<16),0)
    def test_temperature_out_of_range_shuts_down_sensor(self):
        self.lib.model_register_temperature(0);value=ctypes.c_int32(123);self.assertEqual(self.lib.s3_temperature(ctypes.byref(value)),0);self.assertEqual(value.value,123);self.assertEqual(self.lib.model_register_temperature_clock(),0)
    def test_repeated_entropy_and_temperature_leave_idle_power_state(self):
        self.assertEqual(self.lib.model_register_clock(),1);buffer=(ctypes.c_uint8*32)();value=ctypes.c_int32();self.lib.model_register_temperature(150)
        for _ in range(3):
            self.assertEqual(self.lib.s3_entropy(buffer,32),1);self.assertEqual(self.lib.model_register_entropy_running(),1);self.assertEqual(self.lib.s3_temperature(ctypes.byref(value)),1);self.assertEqual(value.value,73150)
            self.assertEqual(self.lib.model_register_get(0x6000883c)>>29&3,2);self.assertEqual(self.lib.model_register_get(0x60008904)&(3<<29),0);self.assertEqual(self.lib.model_register_get(0x600c0018)&(1<<28),0);self.assertEqual(self.lib.model_register_get(0x600c0020)&(1<<28),1<<28);self.assertEqual(self.lib.model_register_get(0x60008074)&(1<<10),0);self.assertEqual(self.lib.model_register_get(0x600c0014)&(1<<15),0)
    def test_touch_oneshot_completion_timeout_and_shutdown(self):
        self.assertEqual(self.lib.s3_touch_init(4),1);value=ctypes.c_uint32();self.assertEqual(self.lib.s3_touch_sample(ctypes.byref(value)),-1);self.lib.model_register_touch(14000,1<<4);self.assertEqual(self.lib.s3_touch_sample(ctypes.byref(value)),-1);self.lib.model_register_touch(14000,1<<6);self.assertEqual(self.lib.s3_touch_sample(ctypes.byref(value)),1);self.assertEqual(value.value,14000)
        self.assertEqual(self.lib.s3_touch_sample(ctypes.byref(value)),-1);self.lib.model_register_touch(0,1<<18);self.assertEqual(self.lib.s3_touch_sample(ctypes.byref(value)),0);self.lib.s3_touch_stop();self.assertEqual(self.lib.model_register_touch_clock(),0)
    def test_usb_phy_routes_vbus_and_id_inputs(self):
        for pin in (19,20):self.lib.model_register_set(0x60009004+4*pin,0x1a5)
        self.assertEqual(self.lib.s3_usb_phy_init(),1)
        self.assertEqual(self.lib.model_register_get(0x60039000)&0x7007f,0x60001)
        for pin in (19,20):self.assertEqual(self.lib.model_register_get(0x60009004+4*pin),0x1a5|3<<10)
        for index,level in [(58,0x38),(59,0x3c),(60,0x38),(61,0x38)]:self.assertEqual(self.lib.model_register_get(0x60004000+0x154+4*index),0x80|level)
    def test_external_memory_permissions_cover_the_fixed_layout(self):
        self.lib.model_register_set(0x60026024,1);self.assertEqual(self.lib.s3_external_memory_protect(),1)
        for region,address,pages,access in ((0,0,2,0xc2),(1,0x20000,40,0xc3),(2,0x2a0000,22,0xc2),(3,0,0,0)):
            self.assertEqual(self.lib.model_register_get(0x60026028+4*region),access);self.assertEqual(self.lib.model_register_get(0x60026038+4*region),address);self.assertEqual(self.lib.model_register_get(0x60026048+4*region),pages)
            self.assertEqual(self.lib.model_register_get(0x60026058+4*region),0 if region else 0xc6);self.assertEqual(self.lib.model_register_get(0x60026068+4*region),0);self.assertEqual(self.lib.model_register_get(0x60026078+4*region),0 if region else 32)
        self.assertEqual(self.lib.model_register_get(0x60026020),1);self.assertEqual(self.lib.model_register_get(0x60026024)&1,0)
    def test_external_memory_error_interrupts_use_the_fatal_route(self):
        self.assertEqual(self.lib.s3_external_memory_protect(),1)
        for source in (56,60,94):self.assertEqual(self.lib.model_register_route(source),3)
        self.assertEqual(self.lib.model_register_get(0x600c40dc)&0x3f,0x3f);self.assertEqual(self.lib.model_register_get(0x600c40e8)&0x1f,0x1f)
    def test_external_memory_existing_lock_is_not_reconfigured(self):
        self.lib.model_register_set(0x60026020,1);self.lib.model_register_set(0x60026028,0x123);self.assertEqual(self.lib.s3_external_memory_protect(),0);self.assertEqual(self.lib.model_register_get(0x60026028),0x123)
    def test_led_transmission_and_clock_shutdown(self):
        self.assertEqual(self.lib.s3_led_init(21),1);self.assertEqual(self.lib.s3_led_write(0x123456,0),1);self.assertEqual(self.lib.model_register_get(0x60016864),0)

    def test_internal_pms_stack_guard_and_runtime_locks(self):
        self.assertEqual(self.lib.s3_memory_protect(0x3fcd1d00,0x3fcd1e00),1);self.assertEqual(self.lib.model_register_get(0x600c1100)&255,0xcd);self.assertEqual(self.lib.s3_memory_protect(0x3fcd1d00,0x3fcd1e00),0)
    def test_peripheral_permissions_preserve_rtc_and_deny_unused_paths(self):
        self.assertEqual(self.lib.s3_memory_protect(0x3fcd1d00,0x3fcd1e00),1);self.assertEqual(self.lib.model_register_get(0x600c1128)&(3<<14),3<<14)
        for address in (0x600c1138,0x600c113c,0x600c1140,0x600c1144):self.assertEqual(self.lib.model_register_get(address),0)
        self.assertEqual(self.lib.model_register_get(0x600c1134)&(3<<6|3<<30),0);self.assertEqual(self.lib.model_register_get(0x600c1124),1)
        self.assertEqual(self.lib.model_register_get(0x600c11bc),1);self.assertEqual(self.lib.model_register_get(0x600c11c0),0xd00000);self.assertEqual(self.lib.model_register_get(0x600c11b8),1)
    def test_unused_dma_masters_and_external_windows_are_denied(self):
        self.assertEqual(self.lib.s3_memory_protect(0x3fcd1d00,0x3fcd1e00),1)
        for index in range(15):self.assertEqual(self.lib.model_register_get(0x600c1038+8*index),1);self.assertEqual(self.lib.model_register_get(0x600c103c+8*index),0)
        self.assertEqual(self.lib.model_register_get(0x600c12a8),1)
        for index in range(3):self.assertEqual(self.lib.model_register_get(0x600c12ac+4*index),0)
        self.assertEqual(self.lib.model_register_get(0x600c10b0),1);self.assertEqual(self.lib.model_register_get(0x600c10b4),2)
    def test_independent_watchdogs_remain_enabled_and_feedable(self):
        self.lib.s3_watchdog_init();self.lib.s3_watchdog_feed();self.assertTrue(self.lib.model_register_get(0x6001f048)&(1<<31));self.assertTrue(self.lib.model_register_get(0x60008098)&(1<<31))
    def test_accelerator_wait_services_transport_without_changing_cpu_frequency(self):
        self.lib.s3_accelerator_wait.argtypes=[ctypes.c_size_t,ctypes.c_uint32,ctypes.c_uint32,ctypes.c_uint32];self.assertEqual(self.lib.model_register_clock(),1);self.assertEqual(self.lib.s3_cpu_set_mhz(240),1);self.assertEqual(self.lib.s3_accelerator_wait(0x6003c818,1,1,3000),0);self.assertGreater(self.lib.model_accelerator_services(),0);self.assertGreater(self.lib.model_accelerator_waits(),0);self.assertEqual(self.lib.s3_cpu_mhz(),240);self.lib.model_register_set(0x6003c818,1);self.assertEqual(self.lib.s3_accelerator_wait(0x6003c818,1,1,3000),1)
    def test_short_mpi_operations_share_the_transport_service_budget(self):
        self.lib.s3_modmul.argtypes=[ctypes.c_void_p,ctypes.c_void_p,ctypes.c_void_p,ctypes.c_size_t,ctypes.c_void_p];self.lib.model_register_time.restype=ctypes.c_uint64;out=ctypes.create_string_buffer(4);a=(7).to_bytes(4,'big');b=(11).to_bytes(4,'big');m=(23).to_bytes(4,'big');self.assertEqual(self.lib.s3_modmul(a,b,m,4,out),1);before=self.lib.model_accelerator_services();start=self.lib.model_register_time()
        for _ in range(200):self.assertEqual(self.lib.s3_modmul(a,b,m,4,out),1);self.assertEqual(int.from_bytes(out.raw,'big'),8)
        self.assertGreater(self.lib.model_register_time()-start,1000);self.assertGreater(self.lib.model_accelerator_services(),before);self.assertEqual(self.lib.model_accelerator_waits(),0);self.assertEqual(self.lib.model_accelerator_dirty(),0)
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
