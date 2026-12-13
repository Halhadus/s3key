/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <inttypes.h>
#include "esp_rom_sys.h"
enum { ESP_LOG_NONE,ESP_LOG_ERROR,ESP_LOG_WARN,ESP_LOG_INFO,ESP_LOG_DEBUG,ESP_LOG_VERBOSE };
#define S3_BOOT_LOG(tag,...) do { (void)(tag);if(0) esp_rom_printf(__VA_ARGS__); } while(0)
#define ESP_LOGE S3_BOOT_LOG
#define ESP_LOGW S3_BOOT_LOG
#define ESP_LOGI S3_BOOT_LOG
#define ESP_LOGD S3_BOOT_LOG
#define ESP_LOGV S3_BOOT_LOG
#define ESP_EARLY_LOGE S3_BOOT_LOG
#define ESP_EARLY_LOGW S3_BOOT_LOG
#define ESP_EARLY_LOGI S3_BOOT_LOG
#define ESP_EARLY_LOGD S3_BOOT_LOG
#define ESP_EARLY_LOGV S3_BOOT_LOG
#define ESP_DRAM_LOGE S3_BOOT_LOG
#define ESP_DRAM_LOGW S3_BOOT_LOG
#define ESP_DRAM_LOGI S3_BOOT_LOG
#define ESP_DRAM_LOGD S3_BOOT_LOG
#define ESP_DRAM_LOGV S3_BOOT_LOG
