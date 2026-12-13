/* Modified for S3Key: local ESP32-S3 implementation. */
/*
 * SPDX-FileCopyrightText: 2015-2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"
#ifdef __cplusplus
extern "C" {
#endif
bool esp_flash_encryption_enabled(void);
bool esp_flash_encrypt_state(void);
bool esp_flash_encrypt_initialized_once(void);
esp_err_t esp_flash_encrypt_init(void);
esp_err_t esp_flash_encrypt_contents(void);
esp_err_t esp_flash_encrypt_enable(void);
bool esp_flash_encrypt_is_write_protected(bool print_error);
esp_err_t esp_flash_encrypt_region(uint32_t src_addr,size_t data_length);
esp_err_t esp_flash_encryption_enable_secure_features(void);
#ifdef __cplusplus
}
#endif
