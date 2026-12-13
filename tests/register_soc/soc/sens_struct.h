/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include_next "soc/sens_struct.h"
#define SENS (*(sens_dev_t *)(uintptr_t)0x60008800)
