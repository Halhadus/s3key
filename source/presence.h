/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
int user_presence(unsigned timeout_ms);
int user_presence_hold(unsigned timeout_ms,unsigned hold_ms);
enum { PRESENCE_BUTTON=1,PRESENCE_TOUCH=2,PRESENCE_EXCLUDED=4,PRESENCE_INVALID=8 };
unsigned presence_inputs(void);
