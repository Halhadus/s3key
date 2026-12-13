/* Modified for S3Key: local ESP32-S3 implementation. */
/*
 * SPDX-FileCopyrightText: 2015-2021 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <strings.h>
#include "esp_flash_encrypt.h"
#include "esp_secure_boot.h"
#include "esp_efuse.h"
#include "esp_efuse_table.h"
#include "esp_log.h"
#include "target_config.h"

static __attribute__((unused)) const char *TAG = "secure_boot";

esp_err_t esp_secure_boot_enable_secure_features(void)
{
    esp_err_t err;
    if ((err = esp_efuse_write_field_bit(ESP_EFUSE_DIS_DIRECT_BOOT)) != ESP_OK) return err;

    ESP_LOGI(TAG, "Enabling Security download mode...");
    err = esp_efuse_enable_rom_secure_download_mode();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Could not enable Security download mode...");
        return err;
    }

    ESP_LOGI(TAG, "Disable hardware & software JTAG...");
    if ((err = esp_efuse_write_field_bit(ESP_EFUSE_DIS_USB_JTAG)) != ESP_OK) return err;
    if ((err = esp_efuse_write_field_bit(ESP_EFUSE_HARD_DIS_JTAG)) != ESP_OK) return err;
    size_t soft_disabled = 0;
    if ((err = esp_efuse_read_field_cnt(ESP_EFUSE_SOFT_DIS_JTAG, &soft_disabled)) != ESP_OK) return err;
    size_t remaining = esp_efuse_get_field_size(ESP_EFUSE_SOFT_DIS_JTAG) - soft_disabled;
    if (remaining && (err = esp_efuse_write_field_cnt(ESP_EFUSE_SOFT_DIS_JTAG, remaining)) != ESP_OK) return err;

    if ((err = esp_efuse_write_field_bit(ESP_EFUSE_SECURE_BOOT_EN)) != ESP_OK) return err;

    bool rd_dis_now = true;
    /* If flash encryption is not enabled yet then don't read-disable efuses yet, do it later in the boot
       when Flash Encryption is being enabled */
    rd_dis_now = esp_flash_encryption_enabled();
    if (rd_dis_now) {
        ESP_LOGI(TAG, "Prevent read disabling of additional efuses...");
        if ((err = esp_efuse_write_field_bit(ESP_EFUSE_WR_DIS_RD_DIS)) != ESP_OK) return err;
    }

    return ESP_OK;
}
