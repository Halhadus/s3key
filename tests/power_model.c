/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../source/power.c"
#include <math.h>
static uint32_t now;
static float measured;
static unsigned pm_failure,temp_failure,executing,temperature_reads,idle_samples,polls,usb_state,current;
int recovery_mode,crypto_fault;
unsigned boot_status;
void model_power_reset(uint32_t base) { now=base;sampled_at=0;temperature=peak=INT32_MIN;valid=configured=0;throttled=suspended=1;max_mhz=80;pm_failure=temp_failure=executing=temperature_reads=idle_samples=polls=usb_state=0;current=0;measured=25;recovery_mode=crypto_fault=boot_status=0; }
void model_power_clock(int maximum,int mhz) {max_mhz=maximum;current=mhz; }
void model_power_get_failure(int value) { if(value) current=0;else current=max_mhz; }
void model_power_temperature(float value) { measured=value; }
void model_power_advance(uint32_t ms) { now+=ms; }
void model_power_failure(unsigned pm,unsigned temp) { pm_failure=pm;temp_failure=temp; }
void model_power_executing(unsigned value) { executing=value; }
unsigned model_power_count(unsigned i) { unsigned values[]={temperature_reads,idle_samples,polls,usb_state};return i<4?values[i]:0; }
uint32_t ticks(void) { return now; }
int usb_is_executing(void) { return executing; }
void touch_idle(void) { idle_samples++; }
void led_poll(void) { polls++; }
void led_suspend(int value) { usb_state=!!value; }
int s3_cpu_set_mhz(unsigned value) { if(pm_failure) return 0;current=value;return 1; }
unsigned s3_cpu_mhz(void) { return current; }
int s3_temperature(int32_t *out) { temperature_reads++;if(temp_failure || !isfinite(measured) || measured< -40 || measured>125) return 0;*out=measured*1000;return 1; }
