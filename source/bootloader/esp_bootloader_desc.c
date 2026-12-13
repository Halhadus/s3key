/* SPDX-FileCopyrightText: 2022-2024 Espressif Systems (Shanghai) CO LTD
 * SPDX-License-Identifier: Apache-2.0
 * Modified for S3Key: firmware release descriptor.
 */
#include "esp_bootloader_desc.h"
#include "release.h"
const esp_bootloader_desc_t esp_bootloader_desc __attribute__((section(".data_bootloader_desc")))={
    .magic_byte=ESP_BOOTLOADER_DESC_MAGIC_BYTE,.secure_version=0,.version=FIRMWARE_VERSION,.idf_ver="S3Key " VERSION,.date_time=""
};
