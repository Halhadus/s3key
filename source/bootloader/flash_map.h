/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#include <stddef.h>
const void *bootloader_mmap(uint32_t address,uint32_t size);
void bootloader_munmap(const void *mapping);
#include <stdbool.h>
#include "esp_err.h"
esp_err_t bootloader_flash_erase_sector(size_t sector);
esp_err_t bootloader_flash_write(size_t address,void *data,size_t size,bool encrypted);
