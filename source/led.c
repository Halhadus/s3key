/* SPDX-License-Identifier: GPL-3.0-or-later. WS2812 status output. */
#include "authenticator.h"
#include "led.h"
#include "power.h"
#include "target_config.h"
#ifndef CONFIG_S3KEY_RGB_GRB
#define CONFIG_S3KEY_RGB_GRB 0
#endif
#include "runtime.h"
static unsigned channel;
static unsigned awaiting,wink_at,winking,suspended=1,last_color=~0u,last_at;
int led_init(void) {
#if CONFIG_S3KEY_RGB_GPIO >= 0
    channel=s3_led_init(CONFIG_S3KEY_RGB_GPIO);return channel;
#else
    return 1;
#endif
}
void led_presence(int waiting) { awaiting=!!waiting;last_at=ticks()-50; }
void led_wink(void) { wink_at=ticks();winking=1; }
void led_suspend(int value) { if(suspended!=(unsigned)!!value) { suspended=!!value;last_at=ticks()-50;last_color=~0u; } }
static unsigned status_color(void) { unsigned blink=(ticks()/250)&1;return suspended?0:recovery_mode || crypto_fault?0x080000:awaiting?(blink?0x080400:0):winking?(blink?0x060006:0):0x000100; }
unsigned led_next_ms(void) { return channel && (awaiting || winking || status_color()!=last_color)?deadline_ms(ticks(),last_at,50):UINT32_MAX; }
void led_poll(void) { if(!channel || (uint32_t)(ticks()-last_at)<50) return;last_at=ticks();if(winking && (uint32_t)(ticks()-wink_at)>=3000) winking=0;unsigned color=status_color();if(color==last_color) return;if(s3_led_write(color,CONFIG_S3KEY_RGB_GRB)) last_color=color; }
