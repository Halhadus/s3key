/* Modified for S3Key: local ESP32-S3 implementation. */
/*
 * SPDX-FileCopyrightText: 2018-2025 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#include "bootloader_config.h"
#include "esp_image_format.h"

#ifdef __cplusplus
extern "C"
{
#endif

bool bootloader_utility_load_partition_table(bootloader_state_t* bs);
int s3_boot_record_slot(const bootloader_state_t *state,unsigned slot);
bool s3_boot_partition_layout(const esp_partition_info_t *partitions,unsigned count);

int bootloader_utility_get_selected_boot_partition(const bootloader_state_t *bs);

__attribute__((__noreturn__)) void bootloader_utility_load_boot_image(const bootloader_state_t *bs, int start_index);

__attribute__((__noreturn__)) void bootloader_reset(void);

esp_err_t bootloader_sha256_flash_contents(uint32_t flash_offset, uint32_t len, uint8_t *digest);

#ifdef __cplusplus
}
#endif
