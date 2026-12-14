# SPDX-License-Identifier: GPL-3.0-or-later
import ctypes,subprocess,unittest
from config import ROOT,BUILD,workspace_init
class PresenceTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        workspace_init();out=BUILD/'host';out.mkdir(exist_ok=True);target=out/'libpresence.so';subprocess.run(['cc','-std=c11','-DHOST_TEST','-shared','-fPIC','-Wl,-Bsymbolic','-fsanitize=undefined','-I'+str(ROOT/'tests/stubs/platform'),'-I'+str(ROOT/'source'),str(ROOT/'source/presence.c'),str(ROOT/'tests/presence_model.c'),'-o',str(target)],check=True);cls.lib=ctypes.CDLL(str(target))
    def run_presence(self,events,hold=25,timeout=1000,base=0,cancel=None,unmount=None):
        self.lib.model_presence_reset(ctypes.c_uint32(base))
        for at,state in events:self.lib.model_presence_event(at,state)
        if cancel is not None:self.lib.model_presence_cancel(cancel)
        if unmount is not None:self.lib.model_presence_unmount(unmount)
        result=self.lib.user_presence_hold(timeout,hold);self.assertEqual(self.lib.model_presence_waiting(),0);self.assertEqual(self.lib.model_presence_touch_running(),0);self.assertGreater(self.lib.model_presence_polls(),0);self.assertEqual(self.lib.model_presence_active_polls(),0);self.assertEqual(self.lib.power_is_active(),1);return result
    def test_button_touch_and_both_have_the_same_presence_effect(self):
        for state in (1,2,3):
            with self.subTest(state=state):self.assertEqual(self.run_presence([(0,0),(50,state)]),1)
    def test_held_input_needs_all_inputs_released_before_new_press(self):
        for held in (1,2,3):
            self.assertEqual(self.run_presence([(0,held),(50,3)]),0)
            self.assertEqual(self.run_presence([(0,held),(100,0),(150,2)]),1);self.assertGreaterEqual(self.lib.model_presence_elapsed(),174)
    def test_short_press_and_release_bounce_do_not_approve(self):
        self.assertEqual(self.run_presence([(0,0),(50,1),(60,0),(100,2),(110,0)]),0)
        self.assertEqual(self.run_presence([(0,1),(30,0),(40,1)]),0)
    def test_reset_requires_continuous_five_second_hold_for_either_input(self):
        for state in (1,2):
            self.assertEqual(self.run_presence([(0,0),(50,state),(5000,0)],hold=5000,timeout=6000),0)
            self.assertEqual(self.run_presence([(0,0),(50,state)],hold=5000,timeout=6000),1);self.assertGreaterEqual(self.lib.model_presence_elapsed(),5049)
    def test_cancel_disconnect_and_second_input_exclusion(self):
        for options in ({'cancel':60},{'unmount':60}):self.assertEqual(self.run_presence([(0,0),(50,3)],hold=5000,timeout=6000,**options),0)
        self.assertEqual(self.run_presence([(0,0),(50,7)]),0)
    def test_invalid_touch_measurement_requires_a_new_release(self):
        self.assertEqual(self.run_presence([(0,0),(50,2),(60,8),(100,2)]),0)
        self.assertEqual(self.run_presence([(0,0),(50,2),(60,8),(100,2),(200,0),(250,1)]),1);self.assertGreaterEqual(self.lib.model_presence_elapsed(),274)
    def test_presence_restores_an_idle_caller_after_approval_or_timeout(self):
        for pressed in (False,True):
            self.lib.model_presence_reset(0);self.lib.power_active(0)
            if pressed:self.lib.model_presence_event(50,1)
            self.assertEqual(self.lib.user_presence_hold(100,25),int(pressed));self.assertEqual(self.lib.power_is_active(),0);self.assertEqual(self.lib.model_presence_active_polls(),0)
    def test_presence_deadlines_work_across_tick_wrap(self):self.assertEqual(self.run_presence([(0,0),(50,2)],base=0xfffffff0),1)
    def test_presence_debounce_with_delayed_scheduling(self):
        for state in (1,2):
            self.lib.model_presence_reset(0);self.lib.model_presence_quantum(10);self.lib.model_presence_event(50,state);self.assertEqual(self.lib.user_presence_hold(1000,25),1);self.assertGreaterEqual(self.lib.model_presence_elapsed(),75);self.assertEqual(self.lib.model_presence_touch_running(),0)
class TouchDriverTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        workspace_init();out=BUILD/'host';out.mkdir(exist_ok=True);cls.libs=[]
        for gpio in (4,14):
            target=out/('libtouch-'+str(gpio)+'.so');subprocess.run(['cc','-std=c11','-DHOST_TEST','-DCONFIG_S3KEY_TOUCH_GPIO='+str(gpio),'-shared','-fPIC','-Wl,-Bsymbolic','-fsanitize=undefined','-I'+str(ROOT/'tests/stubs/touch'),'-I'+str(ROOT/'source'),str(ROOT/'tests/touch_model.c'),'-o',str(target)],check=True);cls.libs.append((gpio,ctypes.CDLL(str(target))))
    def test_gpio_selection_baseline_threshold_and_measurement_freshness(self):
        for gpio,lib in self.libs:
            lib.model_touch_reset(0,10000);self.assertEqual(lib.touch_init(),1);self.assertEqual(lib.touch_begin(),1);self.assertEqual(lib.model_touch_channel(),gpio);self.assertEqual(lib.model_touch_threshold(),500);self.assertEqual(lib.touch_read(),-1)
            for _ in range(8):lib.model_touch_scan(0)
            self.assertEqual(lib.touch_read(),0);lib.model_touch_scan(1<<gpio);self.assertEqual(lib.touch_read(),1);lib.model_touch_advance(101);self.assertEqual(lib.touch_read(),-1)
    def test_driver_setup_failure_never_supplies_presence(self):
        _,lib=self.libs[0]
        for failure in range(1,10):
            with self.subTest(failure=failure):lib.model_touch_reset(failure,10000);self.assertEqual(lib.touch_init(),0);self.assertEqual(lib.touch_read(),-1)
    def test_invalid_baseline_and_measurement_timeout_fail_closed(self):
        _,lib=self.libs[0]
        for baseline in (0,0x3fffff,0xffffffff):lib.model_touch_reset(0,ctypes.c_uint32(baseline));self.assertEqual(lib.touch_init(),0)
        lib.model_touch_reset(0,10000);self.assertEqual(lib.touch_init(),1);self.assertEqual(lib.touch_begin(),1)
        for _ in range(8):lib.model_touch_scan(1<<4)
        self.assertEqual(lib.touch_read(),1);lib.model_touch_timeout();lib.model_touch_scan(1<<4);self.assertEqual(lib.touch_read(),-1)
    def test_sample_age_works_across_tick_wrap(self):
        _,lib=self.libs[0];lib.model_touch_reset(0,10000);self.assertEqual(lib.touch_init(),1);self.assertEqual(lib.touch_begin(),1);lib.model_touch_advance(ctypes.c_uint32(0xfffffff0))
        for _ in range(8):lib.model_touch_scan(0)
        lib.model_touch_advance(30);self.assertEqual(lib.touch_read(),0)
    def test_timeout_recovers_only_after_eight_fresh_released_scans(self):
        for gpio,lib in self.libs:
            lib.model_touch_reset(0,10000);self.assertEqual(lib.touch_init(),1);self.assertEqual(lib.touch_begin(),1)
            for _ in range(8):lib.model_touch_scan(0)
            lib.model_touch_scan(1<<gpio);self.assertEqual(lib.touch_read(),1);lib.model_touch_timeout();self.assertEqual(lib.touch_read(),-1)
            for _ in range(20):lib.model_touch_advance(10);lib.model_touch_scan(1<<gpio);self.assertEqual(lib.touch_read(),-1)
            for _ in range(7):lib.model_touch_advance(10);lib.model_touch_scan(0);self.assertEqual(lib.touch_read(),-1)
            lib.model_touch_advance(10);lib.model_touch_scan(0);self.assertEqual(lib.touch_read(),0);lib.model_touch_scan(1<<gpio);self.assertEqual(lib.touch_read(),1)
    def test_timeout_recovery_restarts_after_press_gap_or_another_timeout(self):
        _,lib=self.libs[0]
        for interruption in ('press','gap','timeout','scan_then_timeout'):
            with self.subTest(interruption=interruption):
                lib.model_touch_reset(0,10000);self.assertEqual(lib.touch_init(),1);self.assertEqual(lib.touch_begin(),1)
                for _ in range(8):lib.model_touch_scan(0)
                lib.model_touch_timeout()
                for _ in range(7):lib.model_touch_advance(10);lib.model_touch_scan(0)
                if interruption=='press':lib.model_touch_scan(1<<4)
                elif interruption=='gap':lib.model_touch_advance(101);lib.model_touch_scan(0)
                elif interruption=='scan_then_timeout':lib.model_touch_scan(0);lib.model_touch_timeout()
                else:lib.model_touch_timeout()
                self.assertEqual(lib.touch_read(),-1)
                for _ in range(7):lib.model_touch_advance(10);lib.model_touch_scan(0);self.assertEqual(lib.touch_read(),-1)
                lib.model_touch_advance(10);lib.model_touch_scan(0);self.assertEqual(lib.touch_read(),0)
    def test_repeated_timeout_recovery_survives_tick_wrap(self):
        _,lib=self.libs[0];lib.model_touch_reset(0,10000);self.assertEqual(lib.touch_init(),1);self.assertEqual(lib.touch_begin(),1);lib.model_touch_advance(ctypes.c_uint32(0xfffffff0))
        for _ in range(8):lib.model_touch_scan(0)
        for _ in range(10):
            lib.model_touch_timeout()
            for _ in range(8):lib.model_touch_advance(10);lib.model_touch_scan(0)
            self.assertEqual(lib.touch_read(),0);lib.model_touch_scan(1<<4);self.assertEqual(lib.touch_read(),1)
    def test_idle_stops_fast_scans_and_new_request_preserves_threshold(self):
        _,lib=self.libs[0];lib.model_touch_reset(0,10000);self.assertEqual(lib.touch_init(),1);self.assertEqual(lib.model_touch_running(),0);initial=lib.model_touch_oneshots();lib.touch_idle();self.assertEqual(lib.model_touch_oneshots(),initial+1)
        self.assertEqual(lib.touch_begin(),1);lib.touch_idle();self.assertEqual(lib.model_touch_oneshots(),initial+1)
        for _ in range(8):lib.model_touch_scan(1<<4)
        self.assertEqual(lib.touch_read(),1);lib.touch_end();self.assertEqual(lib.model_touch_running(),0);self.assertEqual(lib.touch_read(),-1);self.assertEqual(lib.touch_begin(),1);self.assertEqual(lib.model_touch_threshold(),500);self.assertEqual(lib.touch_read(),-1)
        for _ in range(8):lib.model_touch_scan(1<<4)
        self.assertEqual(lib.touch_read(),1);lib.touch_end()
if __name__=='__main__':unittest.main()
