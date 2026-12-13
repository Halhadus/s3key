/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include_next "soc/efuse_struct.h"
#define EFUSE (*(efuse_dev_t *)(uintptr_t)0x60007000)
