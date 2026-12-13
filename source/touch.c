/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "authenticator.h"
#include "touch.h"
#include "runtime.h"
#include "target_config.h"
static unsigned active,scans,fault,released_scans,running,initialized;
static uint32_t sampled_at,baseline;
static int sample(void) { uint32_t value;int result=s3_touch_sample(&value);if(result<0) return 0;uint32_t now=ticks();unsigned gap=(uint32_t)(now-sampled_at)>100;sampled_at=now;if(!result) { fault=1;active=released_scans=0;return 1; }unsigned threshold=(uint64_t)baseline*CONFIG_S3KEY_TOUCH_THRESHOLD_PERCENT/100;if(!threshold) threshold=1;active=value>baseline && value-baseline>=threshold;if(fault) { if(active || gap) released_scans=0;else if(++released_scans>=8) fault=0; }if(!active) baseline=(baseline*15u+value)/16;if(scans<8) scans++;return 1; }
int touch_init(void) { if(!s3_touch_init(CONFIG_S3KEY_TOUCH_GPIO)) return 0;uint64_t sum=0;for(unsigned i=0;i<8;i++) { uint32_t value;int result;do { result=s3_touch_sample(&value);if(result<0) s3_delay_us(100); }while(result<0);if(!result) { s3_touch_stop();return 0; }sum+=value; }baseline=sum/8;s3_touch_stop();initialized=baseline!=0;return initialized; }
int touch_read(void) { if(!running) return -1;sample();if(fault || scans<8 || (uint32_t)(ticks()-sampled_at)>100) return -1;return active; }
int touch_begin(void) { if(!initialized || running) return 0;scans=active=released_scans=0;sampled_at=ticks();running=1;return 1; }
void touch_end(void) { s3_touch_stop();running=active=scans=0; }
void touch_idle(void) { if(!initialized || running) return;uint32_t value;int result;do { result=s3_touch_sample(&value);if(result<0) s3_delay_us(100); }while(result<0);if(!result) fault=1;else { unsigned threshold=(uint64_t)baseline*CONFIG_S3KEY_TOUCH_THRESHOLD_PERCENT/100;if(value<=baseline || value-baseline<threshold) baseline=(baseline*15u+value)/16; }s3_touch_stop(); }
