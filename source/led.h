/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
int led_init(void);
void led_presence(int waiting);
void led_wink(void);
void led_poll(void);
void led_suspend(int suspended);
unsigned led_next_ms(void);
