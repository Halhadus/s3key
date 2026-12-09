/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "key.h"
#include "board.h"
#include "power.h"
#include "esp_pm.h"
#include "esp_private/esp_clk.h"
#include "driver/temperature_sensor.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <math.h>
static temperature_sensor_handle_t sensor;
static uint32_t sampled_at,yielded_at;
static int32_t temperature=INT32_MIN,peak=INT32_MIN;
static unsigned valid,throttled=1,suspended=1,configured,max_mhz=80,range;
static const int ranges[][2]={{20,100},{50,125},{-10,80},{-30,50},{-40,20}};
static int configure(unsigned maximum) { esp_pm_config_t config={.max_freq_mhz=maximum,.min_freq_mhz=80,.light_sleep_enable=false};if(esp_pm_configure(&config)!=ESP_OK) return 0;max_mhz=maximum;configured=1;return 1; }
static int install_sensor(void) { temperature_sensor_config_t config=TEMPERATURE_SENSOR_CONFIG_DEFAULT(ranges[range][0],ranges[range][1]);return temperature_sensor_install(&config,&sensor)==ESP_OK; }
static int read_temperature(int32_t *out) {
    for(unsigned i=0;i<5;i++) {
        float value=NAN;int enabled=sensor || install_sensor();enabled=enabled && temperature_sensor_enable(sensor)==ESP_OK;int ok=enabled && temperature_sensor_get_celsius(sensor,&value)==ESP_OK;
        if(enabled && temperature_sensor_disable(sensor)!=ESP_OK) return 0;
        if(ok && isfinite(value) && value>=-40 && value<=125) { *out=(int32_t)(value*1000);return 1; }
        if(sensor) { if(temperature_sensor_uninstall(sensor)!=ESP_OK) return 0;sensor=0; }range=(range+1)%5;
    }return 0;
}
int power_init(void) { sampled_at=ticks()-5000;return configure(80); }
void power_poll(void) {
    uint32_t now=ticks();if((uint32_t)(now-sampled_at)>=5000) {
        sampled_at=now;int32_t value;valid=read_temperature(&value);
        if(valid) { temperature=value;if(peak==INT32_MIN || value>peak) peak=value;if(value>=75000) throttled=1;else if(value<=65000) throttled=0; }else { temperature=INT32_MIN;throttled=1; }
        unsigned maximum=throttled?80:240;if(maximum!=max_mhz && !configure(maximum)) { configured=0;recovery_mode=1;boot_status=9; }if(!usb_is_executing()) board_touch_idle();
    }board_led_poll();if((uint32_t)(now-yielded_at)>=100) { vTaskDelay(1);yielded_at=ticks(); }
}
void power_usb_suspend(int value) { suspended=!!value;board_led_suspend(suspended); }
unsigned power_next_ms(void) { return deadline_ms(ticks(),sampled_at,5000); }
unsigned power_health(uint8_t *out) {
    esp_pm_config_t config={0};unsigned pm_ok=esp_pm_get_configuration(&config)==ESP_OK;int hz=esp_clk_cpu_freq();
    uint32_t values[]={(uint32_t)temperature,(uint32_t)peak,valid,throttled,pm_ok?(uint32_t)config.min_freq_mhz:UINT32_MAX,pm_ok?(uint32_t)config.max_freq_mhz:UINT32_MAX,suspended,configured && pm_ok && hz>0,hz>0?(uint32_t)hz/1000000:UINT32_MAX};
    for(unsigned i=0;i<9;i++) putle32(out+4*i,values[i]);return sizeof(values);
}
