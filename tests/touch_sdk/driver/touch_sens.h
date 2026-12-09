/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#define ESP_OK 0
#define TOUCH_VOLT_LIM_L_0V5 0
#define TOUCH_VOLT_LIM_H_2V2 1
#define TOUCH_CHARGE_SPEED_7 7
#define TOUCH_INIT_CHARGE_VOLT_DEFAULT 0
#define TOUCH_CHAN_DATA_TYPE_BENCHMARK 2
typedef void *touch_sensor_handle_t;
typedef void *touch_channel_handle_t;
typedef struct { unsigned status_mask; } touch_scan_done_event_data_t,touch_timeout_event_data_t;
typedef struct { unsigned charge_times,low,high; } touch_sensor_sample_config_t;
typedef struct { unsigned sample_cfg_num;touch_sensor_sample_config_t *sample_cfg;float meas_interval_us;unsigned max_meas_time_us; } touch_sensor_config_t;
typedef struct { uint32_t active_thresh[1];unsigned charge_speed,init_charge_volt; } touch_channel_config_t;
typedef struct { unsigned enabled; } touch_sensor_filter_config_t;
typedef struct { bool (*on_scan_done)(touch_sensor_handle_t,const touch_scan_done_event_data_t *,void *);bool (*on_timeout)(touch_sensor_handle_t,const touch_timeout_event_data_t *,void *); } touch_event_callbacks_t;
#define TOUCH_SENSOR_V2_DEFAULT_SAMPLE_CONFIG(times,l,h) {.charge_times=times,.low=l,.high=h}
#define TOUCH_SENSOR_DEFAULT_BASIC_CONFIG(n,p) {.sample_cfg_num=n,.sample_cfg=p}
#define TOUCH_SENSOR_DEFAULT_FILTER_CONFIG() {.enabled=1}
int touch_sensor_new_controller(const touch_sensor_config_t *,touch_sensor_handle_t *);
int touch_sensor_new_channel(touch_sensor_handle_t,int,const touch_channel_config_t *,touch_channel_handle_t *);
int touch_sensor_config_filter(touch_sensor_handle_t,const touch_sensor_filter_config_t *);
int touch_sensor_enable(touch_sensor_handle_t);
int touch_sensor_trigger_oneshot_scanning(touch_sensor_handle_t,int);
int touch_channel_read_data(touch_channel_handle_t,int,uint32_t *);
int touch_sensor_disable(touch_sensor_handle_t);
int touch_sensor_reconfig_channel(touch_channel_handle_t,const touch_channel_config_t *);
int touch_sensor_register_callbacks(touch_sensor_handle_t,const touch_event_callbacks_t *,void *);
int touch_sensor_start_continuous_scanning(touch_sensor_handle_t);
int touch_sensor_stop_continuous_scanning(touch_sensor_handle_t);
int touch_sensor_del_channel(touch_channel_handle_t);
int touch_sensor_del_controller(touch_sensor_handle_t);
