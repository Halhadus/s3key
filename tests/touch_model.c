/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../firmware/touch_esp.c"
static uint32_t now,baseline_value;
static unsigned calls,fail_at,threshold,selected;
static unsigned model_running,starts,oneshots;
static touch_event_callbacks_t callbacks;
static int step(void) { return ++calls==fail_at?-1:ESP_OK; }
uint32_t ticks(void) { return now; }
void model_touch_reset(unsigned failure,unsigned baseline) { controller=channel=0;now=calls=threshold=selected=model_running=starts=oneshots=0;fail_at=failure;baseline_value=baseline;memset(&callbacks,0,sizeof(callbacks));scans=fault=0; }
unsigned model_touch_running(void) { return model_running; }
unsigned model_touch_starts(void) { return starts; }
unsigned model_touch_oneshots(void) { return oneshots; }
void model_touch_advance(uint32_t delta) { now+=delta; }
void model_touch_scan(unsigned mask) { touch_scan_done_event_data_t event={mask};if(callbacks.on_scan_done) callbacks.on_scan_done(controller,&event,0); }
void model_touch_timeout(void) { touch_timeout_event_data_t event={0};if(callbacks.on_timeout) callbacks.on_timeout(controller,&event,0); }
unsigned model_touch_threshold(void) { return threshold; }
unsigned model_touch_channel(void) { return selected; }
int touch_sensor_new_controller(const touch_sensor_config_t *cfg,touch_sensor_handle_t *out) { int result=step();if(!result && cfg->sample_cfg_num==1 && cfg->sample_cfg->charge_times==500 && cfg->meas_interval_us==5000 && cfg->max_meas_time_us==50000) *out=(void *)1;return result; }
int touch_sensor_new_channel(touch_sensor_handle_t sensor,int id,const touch_channel_config_t *cfg,touch_channel_handle_t *out) { (void)sensor;(void)cfg;int result=step();if(!result) { selected=id;*out=(void *)2; }return result; }
int touch_sensor_config_filter(touch_sensor_handle_t sensor,const touch_sensor_filter_config_t *cfg) { (void)sensor;(void)cfg;return step(); }
int touch_sensor_enable(touch_sensor_handle_t sensor) { (void)sensor;return step(); }
int touch_sensor_trigger_oneshot_scanning(touch_sensor_handle_t sensor,int timeout) { (void)sensor;(void)timeout;oneshots++;return step(); }
int touch_channel_read_data(touch_channel_handle_t chan,int type,uint32_t *value) { (void)chan;(void)type;*value=baseline_value;return step(); }
int touch_sensor_disable(touch_sensor_handle_t sensor) { (void)sensor;return step(); }
int touch_sensor_reconfig_channel(touch_channel_handle_t chan,const touch_channel_config_t *cfg) { (void)chan;threshold=cfg->active_thresh[0];return step(); }
int touch_sensor_register_callbacks(touch_sensor_handle_t sensor,const touch_event_callbacks_t *cb,void *ctx) { (void)sensor;(void)ctx;callbacks=*cb;return step(); }
int touch_sensor_start_continuous_scanning(touch_sensor_handle_t sensor) { (void)sensor;int result=step();if(!result) { model_running=1;starts++; }return result; }
int touch_sensor_stop_continuous_scanning(touch_sensor_handle_t sensor) { (void)sensor;model_running=0;return step(); }
int touch_sensor_del_channel(touch_channel_handle_t chan) { (void)chan;return 0; }
int touch_sensor_del_controller(touch_sensor_handle_t sensor) { (void)sensor;return 0; }
