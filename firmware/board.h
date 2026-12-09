/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
int board_led_init(void);
void board_led_presence(int waiting);
void board_led_wink(void);
void board_led_poll(void);
void board_led_suspend(int suspended);
unsigned board_led_next_ms(void);
int user_presence_hold(unsigned timeout_ms,unsigned hold_ms);
enum { BOARD_PRESENCE_BUTTON=1,BOARD_PRESENCE_TOUCH=2,BOARD_PRESENCE_EXCLUDED=4,BOARD_PRESENCE_INVALID=8 };
unsigned board_presence_inputs(void);
int board_touch_init(void);
int board_touch_read(void);
int board_touch_begin(void);
void board_touch_end(void);
void board_touch_idle(void);
