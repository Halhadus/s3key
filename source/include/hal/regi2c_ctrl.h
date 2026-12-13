/* Modified for S3Key: local ESP32-S3 implementation. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "esp_rom_regi2c.h"
#define REGI2C_WRITE_MASK(block,reg,value) esp_rom_regi2c_write_mask(block,block##_HOSTID,reg,reg##_MSB,reg##_LSB,value)
#define REGI2C_READ_MASK(block,reg) esp_rom_regi2c_read_mask(block,block##_HOSTID,reg,reg##_MSB,reg##_LSB)
#define REGI2C_WRITE(block,reg,value) esp_rom_regi2c_write(block,block##_HOSTID,reg,value)
