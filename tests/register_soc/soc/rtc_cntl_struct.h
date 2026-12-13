/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include_next "soc/rtc_cntl_struct.h"
#define RTCCNTL (*(rtc_cntl_dev_t *)(uintptr_t)0x60008000)
