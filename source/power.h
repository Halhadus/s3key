/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
int power_init(void);
void power_poll(void);
void power_active(int active);
int power_is_active(void);
void power_usb_suspend(int suspended);
unsigned power_next_ms(void);
unsigned power_health(uint8_t *out);
static inline unsigned deadline_ms(uint32_t now,uint32_t start,unsigned interval) { uint32_t elapsed=now-start;return elapsed>=interval?0:interval-elapsed; }
