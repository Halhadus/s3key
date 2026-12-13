/* Modified for S3Key: local ESP32-S3 implementation. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "security_policy.h"
#include "esp_efuse_table.h"
#include "bootloader_utility.h"
void bootloader_after_init(void) { if(!s3_roots_provisioned()) { bootloader_reset();return; }if(esp_efuse_write_field_bit(ESP_EFUSE_DIS_USB_SERIAL_JTAG_DOWNLOAD_MODE)!=ESP_OK || esp_efuse_write_field_bit(ESP_EFUSE_DIS_USB_OTG_DOWNLOAD_MODE)!=ESP_OK) bootloader_reset(); }
