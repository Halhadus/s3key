/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "authenticator.h"
#include "led.h"
#include "touch.h"
#include "power.h"
#include "runtime.h"
static uint32_t sampled_at;
static int32_t temperature=INT32_MIN,peak=INT32_MIN;
static unsigned valid,throttled=1,suspended=1,configured,active,min_mhz=80,max_mhz=80;
static int configure(unsigned maximum) { if(!s3_cpu_set_mhz(active?maximum:min_mhz)) return 0;max_mhz=maximum;configured=1;return 1; }
static int read_temperature(int32_t *out) { return s3_temperature(out); }
int power_is_active(void) { return active; }
void power_active(int value) { active=!!value;if(configured && !s3_cpu_set_mhz(active?max_mhz:min_mhz)) { configured=0;recovery_mode=1;boot_status=9; } }
int power_init(void) { active=0;sampled_at=ticks()-5000;return configure(80); }
void power_poll(void) {
    uint32_t now=ticks();if((uint32_t)(now-sampled_at)>=5000) {
        sampled_at=now;int32_t value;valid=read_temperature(&value);
        if(valid) { temperature=value;if(peak==INT32_MIN || value>peak) peak=value;if(value>=75000) throttled=1;else if(value<=65000) throttled=0; }else { temperature=INT32_MIN;throttled=1; }
        unsigned maximum=throttled?80:240;if(maximum!=max_mhz && !configure(maximum)) { configured=0;recovery_mode=1;boot_status=9; }if(!usb_is_executing()) touch_idle();
    }led_poll();
}
void power_usb_suspend(int value) { suspended=!!value;led_suspend(suspended); }
unsigned power_next_ms(void) { return deadline_ms(ticks(),sampled_at,5000); }
unsigned power_health(uint8_t *out) {
    unsigned mhz=s3_cpu_mhz();uint32_t values[]={(uint32_t)temperature,(uint32_t)peak,valid,throttled,min_mhz,max_mhz,suspended,configured && mhz>=min_mhz && mhz<=max_mhz,mhz?mhz:UINT32_MAX};
    for(unsigned i=0;i<9;i++) putle32(out+4*i,values[i]);return sizeof(values);
}
