/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
typedef struct { uint32_t interrupt,instruction,data,misc; } S3BusGuard;
S3BusGuard s3_bus_enter(void);
void s3_bus_leave(S3BusGuard guard);
