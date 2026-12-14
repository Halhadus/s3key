/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "runtime.h"
#include "mmio.h"
#include "soc/rtc_cntl_struct.h"
#include "hal/touch_sensor_ll.h"
#include "hal/touch_sens_types.h"
static unsigned touch_pin,touch_pending;
static uint64_t touch_started;
int s3_touch_init(unsigned pin) {
    if(!pin || pin>14) return 0;touch_pin=pin;touch_pending=0;s3_gpio_input(pin,0);RTCIO.touch_pad[pin].mux_sel=0;RTCIO.touch_pad[pin].fun_ie=0;RTCIO.touch_pad[pin].rue=0;RTCIO.touch_pad[pin].rde=0;s3_change(S3_IOMUX+4+4*pin,(1u<<15)|(1u<<9),0);touch_ll_enable_clock_gate(true);touch_ll_reset_module();touch_ll_enable_channel_mask(1u<<pin);touch_ll_interrupt_disable(TOUCH_LL_INTR_MASK_ALL);touch_ll_interrupt_clear(TOUCH_LL_INTR_MASK_ALL);touch_ll_sleep_set_channel_num(0);touch_ll_set_power_on_wait_cycle(255);touch_ll_set_measure_interval_ticks(160);touch_ll_set_charge_times(500);touch_ll_set_charge_voltage_high_limit(TOUCH_VOLT_LIM_H_2V2);touch_ll_set_charge_voltage_low_limit(TOUCH_VOLT_LIM_L_0V5);touch_ll_set_idle_channel_connection(TOUCH_IDLE_CONN_GND);touch_ll_set_bias_type(TOUCH_BIAS_TYPE_SELF);touch_ll_set_timeout(800000);touch_ll_set_charge_speed(pin,TOUCH_CHARGE_SPEED_7);touch_ll_set_init_charge_voltage(pin,TOUCH_INIT_CHARGE_VOLT_DEFAULT);touch_ll_filter_set_filter_mode(TOUCH_BM_IIR_FILTER_4);touch_ll_filter_set_jitter_step(4);touch_ll_filter_set_denoise_level(1);touch_ll_filter_set_smooth_mode(TOUCH_SMOOTH_IIR_FILTER_2);touch_ll_filter_set_active_hysteresis(2);touch_ll_filter_set_debounce(2);touch_ll_filter_enable(true);touch_ll_enable_fsm_timer(false);touch_ll_set_fsm_mode(TOUCH_FSM_MODE_SW);return 1;
}
int s3_touch_sample(uint32_t *value) {
    if(!touch_pin || !value) return 0;touch_ll_enable_clock_gate(true);if(!touch_pending) { touch_ll_interrupt_clear(TOUCH_LL_INTR_MASK_ALL);touch_ll_trigger_oneshot_measurement();touch_started=s3_time_us();touch_pending=1;return -1; }
    unsigned status=RTCCNTL.int_raw.val;if(status&TOUCH_LL_INTR_MASK_TIMEOUT || (!(status&TOUCH_LL_INTR_MASK_DONE) && s3_time_us()-touch_started>50000)) { touch_ll_force_done_curr_measurement();touch_ll_interrupt_clear(TOUCH_LL_INTR_MASK_ALL);touch_pending=0;return 0; }if(!(status&TOUCH_LL_INTR_MASK_DONE)) return -1;touch_ll_read_chan_data(touch_pin,TOUCH_LL_READ_SMOOTH,value);touch_ll_interrupt_clear(TOUCH_LL_INTR_MASK_ALL);touch_pending=0;return *value && *value<0x3fffff;
}
void s3_touch_stop(void) { if(!touch_pin) return;touch_ll_force_done_curr_measurement();touch_ll_interrupt_clear(TOUCH_LL_INTR_MASK_ALL);touch_ll_enable_clock_gate(false);touch_pending=0; }
