/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../source/touch.c"
static uint32_t now,raw;
static unsigned fail_at,called,oneshots,queued,timeout,channel;
void model_touch_reset(unsigned failure,uint32_t base) { initialized=active=scans=fault=released_scans=running=sampled_at=baseline=0;now=called=oneshots=queued=timeout=0;raw=base;fail_at=failure;channel=UINT32_MAX; }
unsigned model_touch_channel(void) { return channel; }
unsigned model_touch_threshold(void) { return (uint64_t)baseline*CONFIG_S3KEY_TOUCH_THRESHOLD_PERCENT/100; }
void model_touch_advance(uint32_t ms) { now+=ms; }
void model_touch_scan(unsigned mask) { raw=mask?10000+1000:10000;queued=1;sample(); }
void model_touch_timeout(void) { timeout=queued=1;sample(); }
unsigned model_touch_running(void) { return running; }
unsigned model_touch_oneshots(void) { return oneshots; }
uint32_t ticks(void) { return now; }
void s3_delay_us(uint32_t us) { now+=us/1000; }
int s3_touch_init(unsigned pin) { channel=pin;return ++called!=fail_at; }
int s3_touch_sample(uint32_t *value) { if(++called==fail_at) return 0;if(!initialized) { oneshots++;*value=raw;return raw && raw<0x3fffff; }if(!queued && running) return -1;oneshots++;queued=0;if(timeout) { timeout=0;return 0; }*value=raw;return raw && raw<0x3fffff; }
void s3_touch_stop(void) { queued=0; }
