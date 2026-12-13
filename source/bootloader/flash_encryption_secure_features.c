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

static __attribute__((unused)) const char *TAG = "flash_encrypt";

esp_err_t esp_flash_encryption_enable_secure_features(void)
{
    esp_err_t err;
    ESP_LOGI(TAG, "Disable UART bootloader encryption...");
    if ((err = esp_efuse_write_field_bit(ESP_EFUSE_DIS_DOWNLOAD_MANUAL_ENCRYPT)) != ESP_OK) return err;

    ESP_LOGI(TAG, "Disable UART bootloader cache...");
    if ((err = esp_efuse_write_field_bit(ESP_EFUSE_DIS_DOWNLOAD_DCACHE)) != ESP_OK) return err;
    if ((err = esp_efuse_write_field_bit(ESP_EFUSE_DIS_DOWNLOAD_ICACHE)) != ESP_OK) return err;

    ESP_LOGI(TAG, "Disable JTAG...");
    if ((err = esp_efuse_write_field_bit(ESP_EFUSE_HARD_DIS_JTAG)) != ESP_OK) return err;
    if ((err = esp_efuse_write_field_bit(ESP_EFUSE_DIS_USB_JTAG)) != ESP_OK) return err;

    if ((err = esp_efuse_write_field_bit(ESP_EFUSE_DIS_DIRECT_BOOT)) != ESP_OK) return err;

    // This bit is set when enabling Secure Boot V2, but we can't enable it until this later point in the first boot
    // otherwise the Flash Encryption key cannot be read protected
    if ((err = esp_efuse_write_field_bit(ESP_EFUSE_WR_DIS_RD_DIS)) != ESP_OK) return err;

    // Set write-protection for DIS_ICACHE and DIS_DCACHE to prevent bricking chip in case it will be set accidentally.
    // esp32s3 has DIS_ICACHE and DIS_DCACHE. Write-protection bit = 2 for both.
    // List of eFuses with the same write protection bit:
    // DIS_ICACHE, DIS_DCACHE, DIS_DOWNLOAD_ICACHE, DIS_DOWNLOAD_DCACHE,
    // DIS_FORCE_DOWNLOAD, DIS_USB_OTG, DIS_TWAI, DIS_APP_CPU, DIS_PAD_JTAG,
    // DIS_DOWNLOAD_MANUAL_ENCRYPT, DIS_USB_JTAG, DIS_USB_SERIAL_JTAG, STRAP_JTAG_SEL, USB_PHY_SEL.
    if ((err = esp_efuse_write_field_bit(ESP_EFUSE_WR_DIS_DIS_ICACHE)) != ESP_OK) return err;

    return ESP_OK;
}
