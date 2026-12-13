/* Modified for S3Key: local ESP32-S3 implementation. */
/*
 * SPDX-FileCopyrightText: 2020-2021 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "esp_cpu.h"
#include "esp_log.h"
#include "bootloader_common.h"
#include "esp_rom_sys.h"


void __assert_func(const char *file, int line, const char *func, const char *expr)
{

    esp_rom_printf("Assert failed in %s, %s:%d (%s)\r\n", func, file, line, expr);

    while (1) {
    }
}

void abort(void)
{
    if (esp_cpu_dbgr_is_attached()) {
        esp_cpu_dbgr_break();
    }
    while (1) {
    }
}
