/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
int board_led_init(void);
void board_led_presence(int waiting);
void board_led_wink(void);
void board_led_poll(void);
int user_presence_hold(unsigned timeout_ms,unsigned hold_ms);
