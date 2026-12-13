/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include_next "soc/system_struct.h"
#define SYSTEM (*(system_dev_t *)(uintptr_t)0x600c0000)
