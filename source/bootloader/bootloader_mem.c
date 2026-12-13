/* Modified for S3Key: local ESP32-S3 implementation. */
/*
 * SPDX-FileCopyrightText: 2020-2025 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "bootloader_mem.h"
#include "esp_cpu.h"

void bootloader_init_mem(void)
{

    // protect memory region
    esp_cpu_configure_region_protection();
}
