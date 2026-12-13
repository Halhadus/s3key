/* Modified for S3Key: local ESP32-S3 implementation. */
/*
 * SPDX-FileCopyrightText: 2015-2025 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */


// The Lowlevel layer for Touch Sensor

#pragma once

#include <stdlib.h>
#include <stdbool.h>
#include "esp_bit_defs.h"
#include "hal/misc.h"
#include "hal/assert.h"
#include "soc/touch_sensor_periph.h"
#include "soc/rtc_cntl_struct.h"
#include "soc/rtc_io_struct.h"
#include "soc/sens_struct.h"
#include "soc/soc_caps.h"
#include "hal/touch_sens_types.h"

#ifdef __cplusplus
extern "C" {
#endif
#define TOUCH_LL_READ_SMOOTH        0x3

#define TOUCH_LL_TIMER_FORCE_DONE   0x3
#define TOUCH_LL_TIMER_DONE         0x0

#define TOUCH_LL_INTR_MASK_SCAN_DONE        BIT(4)
#define TOUCH_LL_INTR_MASK_DONE             BIT(6)
#define TOUCH_LL_INTR_MASK_ACTIVE           BIT(7)
#define TOUCH_LL_INTR_MASK_INACTIVE         BIT(8)
#define TOUCH_LL_INTR_MASK_TIMEOUT          BIT(18)
#define TOUCH_LL_INTR_MASK_PROX_DONE        BIT(20)
#define TOUCH_LL_INTR_MASK_ALL              (TOUCH_LL_INTR_MASK_SCAN_DONE | \
                                             TOUCH_LL_INTR_MASK_DONE | \
                                             TOUCH_LL_INTR_MASK_ACTIVE | \
                                             TOUCH_LL_INTR_MASK_INACTIVE | \
                                             TOUCH_LL_INTR_MASK_TIMEOUT | \
                                             TOUCH_LL_INTR_MASK_PROX_DONE)

/**
 * Enable/disable clock gate of touch sensor.
 *
 * @param enable true/false.
 */
static inline void touch_ll_enable_clock_gate(bool enable)
{
    RTCCNTL.touch_ctrl2.touch_clkgate_en = enable; //enable touch clock for FSM. or force enable.
}

/**
 * Enable/disable clock gate of touch sensor.
 *
 * @param enable true/false.
 */
static inline void touch_ll_reset_module(void)
{
    RTCCNTL.touch_ctrl2.touch_reset = 1;
    RTCCNTL.touch_ctrl2.touch_reset = 0;    // Should be set 0.
}

/*********************************** Interrupts *******************************/

/**
 * Disable touch sensor interrupt by bitmask.
 *
 * @param int_mask interrupt mask
 */
static inline void touch_ll_interrupt_disable(uint32_t int_mask)
{
    uint32_t mask = int_mask & TOUCH_LL_INTR_MASK_ALL;
    RTCCNTL.int_ena_w1tc.val = mask;
}

/**
 * Clear touch sensor interrupt by bitmask.
 *
 * @param int_mask Pad mask to clear interrupts
 */
__attribute__((always_inline))
static inline void touch_ll_interrupt_clear(uint32_t int_mask)
{
    RTCCNTL.int_clr.val = int_mask & TOUCH_LL_INTR_MASK_ALL;
}

/********************************* Status Info ********************************/

/**************************** Measurement Configuration ***********************/

/**
 * Set the power on wait cycle
 *
 * @param wait_cycles
 */
static inline void touch_ll_set_power_on_wait_cycle(uint32_t wait_cycles)
{
    //the waiting cycles (in 8MHz) between TOUCH_START and TOUCH_XPD
    HAL_FORCE_MODIFY_U32_REG_FIELD(RTCCNTL.touch_ctrl2, touch_xpd_wait, wait_cycles); //wait volt stable
}

/**
 * Set touch sensor touch sensor charge and discharge times of every measurement on a pad.
 *
 * @param charge_times The times of charge and discharge in each measure process of touch channels.
 *                     The timer frequency is RTC_FAST (about 16M). Range: 0 ~ 0xffff.
 */
static inline void touch_ll_set_charge_times( uint16_t charge_times)
{
    HAL_FORCE_MODIFY_U32_REG_FIELD(RTCCNTL.touch_ctrl1, touch_meas_num, charge_times);
}

/**
 * Set touch sensor sleep time.
 *
 * @param interval_ticks    The touch sensor will sleep for some cycles after each measurement.
 *                          interval_ticks decide the interval between each measurement.
 *                          t_sleep = interval_ticks / (RTC_SLOW_CLK frequency).
 *                          The approximate frequency value of RTC_SLOW_CLK can be obtained using rtc_clk_slow_freq_get_hz function.
 */
static inline void touch_ll_set_measure_interval_ticks(uint16_t interval_ticks)
{
    // touch sensor sleep cycle Time = interval_ticks / RTC_SLOW_CLK
    HAL_FORCE_MODIFY_U32_REG_FIELD(RTCCNTL.touch_ctrl1, touch_sleep_cycles, interval_ticks);
}

/**
 * Set the Touch pad charge speed.
 *
 * @param touch_num     Touch channel number
 * @param charge_speed  Charge speed of this touch channel
 */
static inline void touch_ll_set_charge_speed(uint32_t touch_num, touch_charge_speed_t charge_speed)
{
#define CHARGE_SPEED_MASK(val, num) ((val) << (29 - (num) * 3))
    uint32_t speed_mask = 0;
    if (touch_num < 10) {
        speed_mask = RTCCNTL.touch_dac.val;
        speed_mask &= ~CHARGE_SPEED_MASK(0x07, touch_num);  // clear the old value
        RTCCNTL.touch_dac.val = speed_mask | CHARGE_SPEED_MASK(charge_speed, touch_num);
    } else {
        speed_mask = RTCCNTL.touch_dac1.val;
        speed_mask &= ~CHARGE_SPEED_MASK(0x07, touch_num - 10);  // clear the old value
        RTCCNTL.touch_dac1.val = speed_mask | CHARGE_SPEED_MASK(charge_speed, touch_num - 10);
    }
#undef CHARGE_SPEED_MASK
}

/**
 * Set the upper limitation of the touch channel voltage while charging
 *
 * @param high_lim      The high(upper) limitation of charge
 */
static inline void touch_ll_set_charge_voltage_high_limit(touch_volt_lim_h_t high_lim)
{
    RTCCNTL.touch_ctrl2.touch_drefh = (uint32_t)high_lim & 0x3;
    RTCCNTL.touch_ctrl2.touch_drange = (uint32_t)high_lim >> 2;
}

/**
 * Set the lower limitation of the touch channel voltage while discharging
 *
 * @param low_lim      The lower limitation of discharge
 */
static inline void touch_ll_set_charge_voltage_low_limit(touch_volt_lim_l_t low_lim)
{
    RTCCNTL.touch_ctrl2.touch_drefl = low_lim;
}

/**
 * Set the initial charge voltage of touch channel
 * i.e., the touch pad measurement start from a low voltage or a high voltage
 *
 * @param touch_num         Touch channel number
 * @param init_charge_volt  The initial charge voltage
 */
static inline void touch_ll_set_init_charge_voltage(uint32_t touch_num, touch_init_charge_volt_t init_charge_volt)
{
    if (init_charge_volt == TOUCH_INIT_CHARGE_VOLT_FLOAT) {
        RTCIO.touch_pad[touch_num].xpd = 0;
    } else {
        RTCIO.touch_pad[touch_num].xpd = 1;
        RTCIO.touch_pad[touch_num].tie_opt = init_charge_volt;
    }
}

/**
 * Set the connection of the idle channel
 * The idle channel is the channel that is enabled and powered on but not under measurement.
 *
 * @param idle_conn
 */
static inline void touch_ll_set_idle_channel_connection(touch_idle_conn_t idle_conn)
{
    RTCCNTL.touch_scan_ctrl.touch_inactive_connection = idle_conn;
}

/**
 * Enable touch sensor channel. Register touch channel into touch sensor measurement group.
 * The working mode of the touch sensor is simultaneous measurement.
 * This function will set the measure bits according to the given bitmask.
 *
 * @note  If set this mask, the FSM timer should be stop firstly.
 * @note  The touch sensor that in scan map, should be deinit GPIO function firstly.
 * @param enable_mask bitmask of touch sensor scan group.
 *        e.g. TOUCH_PAD_NUM1 -> BIT(1)
 * @return
 *      - ESP_OK on success
 */
static inline void touch_ll_enable_channel_mask(uint16_t enable_mask)
{
    RTCCNTL.touch_scan_ctrl.touch_scan_pad_map  = enable_mask;
    SENS.sar_touch_conf.touch_outen = enable_mask;
}

/**
 * Set the timeout to enable or disable the check for all touch sensor channels measurements.
 * When the touch reading of a touch channel exceeds the measurement threshold,
 * If enable: a timeout interrupt will be generated and it will go to the next channel measurement.
 * If disable: the FSM is always on the channel, until the measurement of this channel is over.
 *
 * @param timeout_cycles The maximum time cycles of the measurement on one channel.
 *                       Set to 0 to disable the timeout.
 *                       Set to non-zero to enable the timeout and set the timeout cycles.
 */
static inline void touch_ll_set_timeout(uint32_t timeout_cycles)
{
    if (timeout_cycles) {
        RTCCNTL.touch_timeout_ctrl.touch_timeout_num = timeout_cycles;
        RTCCNTL.touch_timeout_ctrl.touch_timeout_en = 1;
    } else {
        RTCCNTL.touch_timeout_ctrl.touch_timeout_en = 0;
    }
}

/**
 * Select touch sensor dbias to save power in sleep mode.
 *
 * @note If change the dbias, the reading of touch sensor will changed. Users should make sure the threshold.
 */
static inline void touch_ll_set_bias_type(touch_bias_type_t bias_type)
{
    RTCCNTL.touch_ctrl2.touch_dbias = bias_type;
}

/********************************* FSM Operation ******************************/
/**
 * Touch timer trigger measurement and always wait measurement done.
 * Force done for touch timer ensures that the timer always can get the measurement done signal.
 * @note The `force done` signal should last as least one slow clock tick
 */
__attribute__((always_inline))
static inline void touch_ll_force_done_curr_measurement(void)
{
    RTCCNTL.touch_ctrl2.touch_timer_force_done = TOUCH_LL_TIMER_FORCE_DONE;
    RTCCNTL.touch_ctrl2.touch_timer_force_done = TOUCH_LL_TIMER_DONE;
}

/**
 * Enable touch sensor FSM timer trigger (continuous) mode or software trigger (oneshot) mode.
 *
 * @param enable Enable FSM timer mode.
 *        True: the FSM will trigger scanning repeatedly under the control of the hardware timer (continuous mode)
 *        False: the FSM will trigger scanning once under the control of the software (continuous mode)
 */
__attribute__((always_inline))
static inline void touch_ll_enable_fsm_timer(bool enable)
{
    touch_ll_force_done_curr_measurement();
    // Set 0 to start by timer, otherwise by software
    RTCCNTL.touch_ctrl2.touch_start_force = !enable;
}

/**
 * Enable the touch sensor FSM start signal from software
 */
__attribute__((always_inline))
static inline void touch_ll_trigger_oneshot_measurement(void)
{
    RTCCNTL.touch_ctrl2.touch_start_en = 1;
    RTCCNTL.touch_ctrl2.touch_start_en = 0;
}

/****************************** Benchmark Operation ***************************/

/************************************** Data **********************************/
/**
 * Get the data of the touch channel according to the types
 *
 * @param touch_num touch pad index
 * @param type  data type
 *              0/1: TOUCH_LL_READ_RAW, raw data of touch channel
 *              2:   TOUCH_LL_READ_BENCHMARK, benchmark value of touch channel,
 *                   the benchmark value is the maximum during the first measurement period
 *              3:   TOUCH_LL_READ_SMOOTH, the smoothed data that obtained by filtering the raw data.
 * @param data pointer to the data
 */
__attribute__((always_inline))
static inline void touch_ll_read_chan_data(uint32_t touch_num, uint8_t type, uint32_t *data)
{
    HAL_ASSERT(type <= TOUCH_LL_READ_SMOOTH);
    HAL_ASSERT(touch_num > 0);
    SENS.sar_touch_conf.touch_data_sel = type;
    *data = SENS.sar_touch_status[touch_num - 1].touch_pad_data;
}

/****************************** Filter Configuration **************************/

/**
 * Enable or disable touch sensor filter and detection algorithm.
 * For more details on the detection algorithm, please refer to the application documentation.
 */
static inline void touch_ll_filter_enable(bool enable)
{
    RTCCNTL.touch_filter_ctrl.touch_filter_en = enable;
}

/**
 * Set filter mode. The input of the filter is the raw value of touch reading,
 * and the output of the filter is involved in the judgment of the touch state.
 *
 * @param mode Filter mode type. Refer to ``touch_benchmark_filter_mode_t``.
 */
static inline void touch_ll_filter_set_filter_mode(touch_benchmark_filter_mode_t mode)
{
    RTCCNTL.touch_filter_ctrl.touch_filter_mode = mode;
}

/**
 * Set jitter filter step size.
 * If filter mode is jitter, should set filter step for jitter.
 * Range: 0 ~ 15
 *
 * @param step The step size of the data change.
 */
static inline void touch_ll_filter_set_jitter_step(uint32_t step)
{
    RTCCNTL.touch_filter_ctrl.touch_jitter_step = step;
}

/**
 * Set the denoise coefficient regarding the denoise level.
 *
 * @param denoise_lvl   Range [0 ~ 4]. 0 = no noise resistance, otherwise higher denoise_lvl means more noise resistance.
 *                      0 = no noise resistance
 *                      1 = noise resistance is 1/4 benchmark
 *                      2 = noise resistance is 3/8 benchmark
 *                      3 = noise resistance is 1/2 benchmark
 *                      4 = noise resistance is 1 benchmark
 */
static inline void touch_ll_filter_set_denoise_level(int denoise_lvl)
{
    HAL_ASSERT(denoise_lvl >= 0 && denoise_lvl <= 4);
    bool always_update = denoise_lvl == 0;
    /* Map denoise level to actual noise threshold coefficients
       denoise_lvl=1 -> noise_thresh=2, 1/4 benchmark
       denoise_lvl=2 -> noise_thresh=1, 3/8 benchmark
       denoise_lvl=3 -> noise_thresh=0, 1/2 benchmark
       denoise_lvl=4 -> noise_thresh=3, 1   benchmark */
    uint32_t noise_thresh = denoise_lvl == 4 ? 3 : 3 - denoise_lvl;

    RTCCNTL.touch_filter_ctrl.touch_bypass_noise_thres = always_update;
    RTCCNTL.touch_filter_ctrl.touch_noise_thres = always_update ? 0 : noise_thresh;

    RTCCNTL.touch_filter_ctrl.touch_bypass_nn_thres = always_update;
    RTCCNTL.touch_filter_ctrl.config2 = always_update ? 0 : noise_thresh;
    RTCCNTL.touch_filter_ctrl.config1 = 0xF;
}

/**
 * Set the hysteresis value of the active threshold
 * While the touch data is greater than active_threshold + hysteresis and last for several ticks, the channel is activated,
 * and while the touch data is smaller than active_threshold - hysteresis and last for several ticks, the channel is inactivated
 *
 * @param hysteresis The hysteresis value of active threshold
 */
static inline void touch_ll_filter_set_active_hysteresis(uint32_t hysteresis)
{
    RTCCNTL.touch_filter_ctrl.config3 = hysteresis;
}

/**
 * Set filter mode. The input to the filter is raw data and the output is the smooth data.
 * The smooth data is used to determine the touch status.
 *
 * @param mode Filter mode type. Refer to ``touch_smooth_filter_mode_t``.
 */
static inline void touch_ll_filter_set_smooth_mode(touch_smooth_filter_mode_t mode)
{
    RTCCNTL.touch_filter_ctrl.touch_smooth_lvl = mode;
}

/**
 * Set debounce count, such as `n`. If the measured values continue to exceed
 * the threshold for `n+1` times, it is determined that the touch sensor state changes.
 *
 * @param dbc_cnt Debounce count value.
 */
static inline void touch_ll_filter_set_debounce(uint32_t dbc_cnt)
{
    RTCCNTL.touch_filter_ctrl.touch_debounce = dbc_cnt;
}

/**************************** Sleep Configurations ****************************/

/**
 * Set touch channel number for sleep channel.
 *
 * @note Only one touch sensor channel is supported in deep sleep mode.
 * @param touch_num Touch sensor channel number.
 */
static inline void touch_ll_sleep_set_channel_num(uint32_t touch_num)
{
    RTCCNTL.touch_slp_thres.touch_slp_pad = touch_num;
}

/************************* Waterproof Configurations **************************/

/****************************** Proximity Sensing *****************************/

/******************************* Denoise Channel ******************************/

/******************************************************************************/

/******************************************************************************/
#include "hal/touch_sensor_legacy_types.h"

/**
 * Set touch sensor FSM mode.
 *        The measurement action can be triggered by the hardware timer, as well as by the software instruction.
 *
 * @param mode FSM mode.
 */
__attribute__((always_inline))
static inline void touch_ll_set_fsm_mode(touch_fsm_mode_t mode)
{
    RTCCNTL.touch_ctrl2.touch_start_force = mode;
}

/************************ Filter register setting ************************/

/************************ Denoise register setting ************************/

/************************ Waterproof register setting ************************/

/************************ Proximity register setting ************************/

/************** sleep pad setting ***********************/

/* Workaround: Note: sleep pad raw data is not in `sar_touch_slp_status` */

#ifdef __cplusplus
}
#endif
