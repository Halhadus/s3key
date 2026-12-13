/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include_next "soc/rtc_io_struct.h"
#define RTCIO (*(rtc_io_dev_t *)(uintptr_t)0x60008400)
