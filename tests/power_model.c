/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../firmware/power_esp.c"
static uint32_t now;
static float measured;
static unsigned pm_failure,temp_failure,executing,enabled,installs,enables,disables,idle_samples,polls,usb_state;
static int low,high;
static esp_pm_config_t sdk_config;
static int cpu_hz,get_failure;
int recovery_mode,crypto_fault;
unsigned boot_status;
void model_power_reset(uint32_t base) { now=base;sensor=0;sampled_at=yielded_at=0;temperature=peak=INT32_MIN;valid=configured=range=0;throttled=suspended=1;max_mhz=80;pm_failure=temp_failure=executing=enabled=installs=enables=disables=idle_samples=polls=usb_state=0;measured=25;recovery_mode=crypto_fault=boot_status=0;memset(&sdk_config,0,sizeof(sdk_config));cpu_hz=get_failure=0; }
void model_power_clock(int minimum,int maximum,int current) { sdk_config.min_freq_mhz=minimum;sdk_config.max_freq_mhz=maximum;cpu_hz=current*1000000; }
void model_power_get_failure(int value) { get_failure=value; }
void model_power_temperature(float value) { measured=value; }
void model_power_advance(uint32_t ms) { now+=ms; }
void model_power_failure(unsigned pm,unsigned temp) { pm_failure=pm;temp_failure=temp; }
void model_power_executing(unsigned value) { executing=value; }
unsigned model_power_count(unsigned i) { unsigned values[]={installs,enables,disables,idle_samples,polls,usb_state,enabled};return i<7?values[i]:0; }
uint32_t ticks(void) { return now; }
void vTaskDelay(unsigned ticks) { now+=ticks*10; }
int usb_is_executing(void) { return executing; }
void board_touch_idle(void) { idle_samples++; }
void board_led_poll(void) { polls++; }
void board_led_suspend(int value) { usb_state=!!value; }
int esp_pm_configure(const esp_pm_config_t *config) { if(pm_failure || config->min_freq_mhz!=80 || (config->max_freq_mhz!=80 && config->max_freq_mhz!=240) || config->light_sleep_enable) return -1;sdk_config=*config;cpu_hz=config->max_freq_mhz*1000000;return ESP_OK; }
int esp_pm_get_configuration(void *config) { if(get_failure) return -1;*(esp_pm_config_t *)config=sdk_config;return ESP_OK; }
int esp_clk_cpu_freq(void) { return cpu_hz; }
int temperature_sensor_install(const temperature_sensor_config_t *config,temperature_sensor_handle_t *out) { installs++;if(temp_failure) return -1;low=config->range_min;high=config->range_max;*out=(void *)1;return ESP_OK; }
int temperature_sensor_uninstall(temperature_sensor_handle_t handle) { (void)handle;return enabled?-1:ESP_OK; }
int temperature_sensor_enable(temperature_sensor_handle_t handle) { (void)handle;if(enabled) return -1;enabled=1;enables++;return ESP_OK; }
int temperature_sensor_disable(temperature_sensor_handle_t handle) { (void)handle;if(!enabled) return -1;enabled=0;disables++;return ESP_OK; }
int temperature_sensor_get_celsius(temperature_sensor_handle_t handle,float *out) { (void)handle;*out=measured;return !temp_failure && enabled && isfinite(measured) && measured>=low && measured<=high?ESP_OK:-1; }
