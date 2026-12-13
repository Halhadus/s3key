/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../source/led.c"
static uint32_t now;
static unsigned transmits,failure,sent_color;
int recovery_mode,crypto_fault;
void model_led_reset(void) { channel=0;now=100;awaiting=wink_at=winking=last_at=transmits=failure=sent_color=0;suspended=1;last_color=~0u;recovery_mode=crypto_fault=0; }
void model_led_advance(unsigned ms) { now+=ms; }
void model_led_failure(unsigned value) { failure=value; }
unsigned model_led_count(unsigned i) { unsigned values[]={transmits,sent_color};return i<2?values[i]:0; }
uint32_t ticks(void) { return now; }
int s3_led_init(unsigned pin) { return pin==21; }
int s3_led_write(uint32_t color,int grb) { (void)grb;transmits++;if(failure) return 0;sent_color=color;return 1; }
