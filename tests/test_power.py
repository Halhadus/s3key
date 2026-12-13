# SPDX-License-Identifier: GPL-3.0-or-later
import ctypes,struct,subprocess,unittest
from config import ROOT,BUILD,workspace_init
class PowerTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        workspace_init();out=BUILD/'host';out.mkdir(exist_ok=True);target=out/'libpower.so';subprocess.run(['cc','-std=c11','-DHOST_TEST','-shared','-fPIC','-Wl,-Bsymbolic','-fsanitize=undefined','-I'+str(ROOT/'tests/stubs/platform'),'-I'+str(ROOT/'source'),str(ROOT/'tests/power_model.c'),str(ROOT/'source/codec.c'),'-lm','-o',str(target)],check=True);cls.lib=ctypes.CDLL(str(target));cls.lib.model_power_temperature.argtypes=[ctypes.c_float]
    def setUp(self):self.lib.model_power_reset(0);self.assertEqual(self.lib.power_init(),1)
    def health(self):
        out=ctypes.create_string_buffer(36);self.assertEqual(self.lib.power_health(out),36);return struct.unpack('<2i7I',out.raw)
    def sample(self,value):self.lib.model_power_temperature(value);self.lib.model_power_advance(5000);self.lib.power_poll();return self.health()
    def test_idle_sampling_and_sensor_duty_cycle(self):
        self.lib.power_poll();self.assertEqual(self.health(),(25000,25000,1,0,80,240,1,1,80));self.assertEqual(self.lib.power_next_ms(),5000)
        for _ in range(100):self.lib.power_poll()
        self.assertEqual(self.lib.model_power_count(0),1);self.assertEqual(self.lib.model_power_count(1),1)
    def test_thermal_hysteresis_and_peak_preserve_function_availability(self):
        self.lib.power_poll();self.assertEqual(self.sample(75)[3:6],(1,80,80));self.assertEqual(self.sample(70)[3:6],(1,80,80));self.assertEqual(self.sample(65)[3:6],(0,80,240));self.assertEqual(self.health()[1],75000);self.assertEqual(ctypes.c_int.in_dll(self.lib,'crypto_fault').value,0)
    def test_temperature_ranges_cover_cold_and_hot_readings(self):
        for value in (-35,-5,25,95,120):
            with self.subTest(value=value):self.assertEqual(self.sample(value)[0],value*1000);self.assertEqual(self.health()[2],1)
    def test_sensor_failure_reports_unknown_and_recovers(self):
        self.lib.power_poll();self.lib.model_power_failure(0,1);values=self.sample(25);self.assertEqual(values[0],-2147483648);self.assertEqual(values[2:6],(0,1,80,80));self.lib.model_power_failure(0,0);self.assertEqual(self.sample(30)[2:6],(1,0,80,240))
    def test_pm_configuration_failure_enters_recovery(self):
        self.lib.model_power_failure(1,0);self.lib.power_poll();self.assertEqual(self.health()[7],0);self.assertEqual(ctypes.c_int.in_dll(self.lib,'recovery_mode').value,1);self.assertEqual(ctypes.c_uint.in_dll(self.lib,'boot_status').value,9)
    def test_suspend_changes_led_and_idle_touch_never_runs_during_request(self):
        self.lib.power_usb_suspend(0);self.assertEqual(self.health()[6],0);self.assertEqual(self.lib.model_power_count(3),0);self.lib.model_power_executing(1);self.lib.power_poll();self.assertEqual(self.lib.model_power_count(1),0);self.lib.model_power_executing(0);self.sample(25);self.assertEqual(self.lib.model_power_count(1),1);self.lib.power_usb_suspend(1);self.assertEqual(self.health()[6],1);self.assertEqual(self.lib.model_power_count(3),1)
    def test_temperature_deadline_survives_uptime_wrap(self):
        self.lib.model_power_reset(ctypes.c_uint32(0xfffffff0));self.assertEqual(self.lib.power_init(),1);self.lib.power_poll();self.assertGreater(self.lib.power_next_ms(),4900);self.lib.model_power_advance(5000);self.lib.power_poll();self.assertEqual(self.health()[0],25000)
    def test_health_reads_clock_independently_from_policy(self):
        self.lib.power_poll();self.lib.model_power_clock(240,80);values=self.health();self.assertEqual(values[4:6],(80,240));self.assertEqual(values[8],80)
        self.lib.model_power_clock(160,160);values=self.health();self.assertEqual(values[4:6],(80,160));self.assertEqual(values[8],160)
    def test_unavailable_clock_data_is_reported_without_policy_fallback(self):
        self.lib.power_poll();self.lib.model_power_get_failure(1);values=self.health();self.assertEqual(values[4:6],(80,240));self.assertEqual(values[7],0);self.assertEqual(values[8],0xffffffff)
        self.lib.model_power_get_failure(0);self.lib.model_power_clock(240,0);values=self.health();self.assertEqual(values[7],0);self.assertEqual(values[8],0xffffffff)
    def test_idle_limit_changes_do_not_boost_the_cpu(self):
        self.lib.power_poll();self.assertEqual(self.health()[8],80);self.assertEqual(self.sample(75)[8],80);self.assertEqual(self.sample(65)[8],80);self.assertEqual(self.health()[5],240)
    def test_active_work_obeys_thermal_limit_then_returns_to_idle(self):
        self.lib.power_poll();self.lib.power_active(1);self.assertEqual(self.health()[8],240);self.assertEqual(self.sample(75)[8],80);self.assertEqual(self.sample(65)[8],240);self.lib.power_active(0);self.assertEqual(self.health()[8],80);self.assertEqual(self.lib.power_is_active(),0)
if __name__=='__main__':unittest.main()
