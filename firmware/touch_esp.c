/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "key.h"
#include "board.h"
#include "sdkconfig.h"
#include "driver/touch_sens.h"
#include "freertos/FreeRTOS.h"
static touch_sensor_handle_t controller;
static touch_channel_handle_t channel;
static portMUX_TYPE sample_lock=portMUX_INITIALIZER_UNLOCKED;
static unsigned active,scans,fault,released_scans,running;
static uint32_t sampled_at;
static bool scanned(touch_sensor_handle_t sensor,const touch_scan_done_event_data_t *event,void *context) {
    (void)sensor;(void)context;uint32_t now=ticks();portENTER_CRITICAL_ISR(&sample_lock);if(!running) { portEXIT_CRITICAL_ISR(&sample_lock);return false; }active=!!(event->status_mask&(1u<<CONFIG_S3KEY_TOUCH_GPIO));
    if(fault) { if(active || (uint32_t)(now-sampled_at)>100) released_scans=0;else if(++released_scans>=8) fault=0; }
    sampled_at=now;if(scans<8) scans++;portEXIT_CRITICAL_ISR(&sample_lock);return false;
}
static bool timed_out(touch_sensor_handle_t sensor,const touch_timeout_event_data_t *event,void *context) { (void)sensor;(void)event;(void)context;portENTER_CRITICAL_ISR(&sample_lock);fault=1;active=released_scans=0;portEXIT_CRITICAL_ISR(&sample_lock);return false; }
int board_touch_init(void) {
    unsigned enabled=0;portENTER_CRITICAL(&sample_lock);active=scans=fault=released_scans=running=0;portEXIT_CRITICAL(&sample_lock);
    touch_sensor_sample_config_t sample=TOUCH_SENSOR_V2_DEFAULT_SAMPLE_CONFIG(500,TOUCH_VOLT_LIM_L_0V5,TOUCH_VOLT_LIM_H_2V2);
    touch_sensor_config_t config=TOUCH_SENSOR_DEFAULT_BASIC_CONFIG(1,&sample);config.meas_interval_us=5000;config.max_meas_time_us=50000;
    touch_channel_config_t pad={.active_thresh={2000},.charge_speed=TOUCH_CHARGE_SPEED_7,.init_charge_volt=TOUCH_INIT_CHARGE_VOLT_DEFAULT};
    touch_sensor_filter_config_t filter=TOUCH_SENSOR_DEFAULT_FILTER_CONFIG();uint32_t baseline=0;
    if(touch_sensor_new_controller(&config,&controller)!=ESP_OK || touch_sensor_new_channel(controller,CONFIG_S3KEY_TOUCH_GPIO,&pad,&channel)!=ESP_OK || touch_sensor_config_filter(controller,&filter)!=ESP_OK) goto fail;
    if(touch_sensor_enable(controller)!=ESP_OK) goto fail;enabled=1;
    for(unsigned i=0;i<3;i++) if(touch_sensor_trigger_oneshot_scanning(controller,100)!=ESP_OK) goto fail;
    if(touch_channel_read_data(channel,TOUCH_CHAN_DATA_TYPE_BENCHMARK,&baseline)!=ESP_OK || !baseline || baseline>=0x3fffffu) goto fail;
    if(touch_sensor_disable(controller)!=ESP_OK) goto fail;enabled=0;
    pad.active_thresh[0]=(uint64_t)baseline*CONFIG_S3KEY_TOUCH_THRESHOLD_PERCENT/100;if(!pad.active_thresh[0]) pad.active_thresh[0]=1;
    touch_event_callbacks_t callbacks={.on_scan_done=scanned,.on_timeout=timed_out};
    if(touch_sensor_reconfig_channel(channel,&pad)!=ESP_OK || touch_sensor_register_callbacks(controller,&callbacks,0)!=ESP_OK || touch_sensor_enable(controller)!=ESP_OK) goto fail;enabled=1;
    for(unsigned i=0;i<3;i++) if(touch_sensor_trigger_oneshot_scanning(controller,100)!=ESP_OK) goto fail;return 1;
fail:
    portENTER_CRITICAL(&sample_lock);fault=1;portEXIT_CRITICAL(&sample_lock);if(enabled) touch_sensor_disable(controller);if(channel) touch_sensor_del_channel(channel);if(controller) touch_sensor_del_controller(controller);channel=0;controller=0;return 0;
}
int board_touch_read(void) { portENTER_CRITICAL(&sample_lock);uint32_t sampled=sampled_at;unsigned invalid=!running || fault || scans<8,pressed=active;portEXIT_CRITICAL(&sample_lock);if(invalid || (uint32_t)(ticks()-sampled)>100) return -1;return !!pressed; }
int board_touch_begin(void) {
    if(!channel || running) return 0;portENTER_CRITICAL(&sample_lock);scans=active=released_scans=0;sampled_at=ticks();running=1;portEXIT_CRITICAL(&sample_lock);
    if(touch_sensor_start_continuous_scanning(controller)==ESP_OK) return 1;portENTER_CRITICAL(&sample_lock);running=0;fault=1;portEXIT_CRITICAL(&sample_lock);return 0;
}
void board_touch_end(void) { if(!running) return;int ok=touch_sensor_stop_continuous_scanning(controller)==ESP_OK;portENTER_CRITICAL(&sample_lock);running=0;active=scans=0;if(!ok) fault=1;portEXIT_CRITICAL(&sample_lock); }
void board_touch_idle(void) { if(channel && !running && touch_sensor_trigger_oneshot_scanning(controller,100)!=ESP_OK) { portENTER_CRITICAL(&sample_lock);fault=1;portEXIT_CRITICAL(&sample_lock); } }
