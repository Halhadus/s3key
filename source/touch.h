/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
int touch_init(void);
int touch_read(void);
int touch_begin(void);
void touch_end(void);
void touch_idle(void);
