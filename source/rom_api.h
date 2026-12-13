/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
typedef void (*RomIsr)(void *);
void ets_isr_attach(int number,RomIsr handler,void *argument);
void ets_isr_mask(uint32_t mask);
void ets_isr_unmask(uint32_t mask);
void intr_matrix_set(int core,unsigned source,unsigned number);
void ets_delay_us(uint32_t microseconds);
void ets_update_cpu_frequency(uint32_t mhz);
void software_reset(void) __attribute__((noreturn));
int Cache_Dbus_MMU_Set(unsigned ext_ram,unsigned virtual_address,unsigned physical_address,unsigned page_size,unsigned pages,unsigned fixed);
uint32_t rom_Cache_Suspend_ICache(void);
uint32_t rom_Cache_Suspend_DCache(void);
void Cache_Resume_ICache(uint32_t state);
void Cache_Resume_DCache(uint32_t state);
void Cache_Invalidate_DCache_All(void);
void Cache_WriteBack_All(void);
#include "esp_rom_spiflash.h"
esp_rom_spiflash_result_t esp_rom_spiflash_unlock(void);
bool ets_efuse_secure_boot_enabled(void);
bool ets_efuse_cache_encryption_enabled(void);
#include "rom/efuse.h"
typedef struct { const void *digest[3];bool revoke; } RomBootKeys;
int ets_secure_boot_read_key_digests(RomBootKeys *keys);
uint32_t ets_secure_boot_verify_signature(const void *signature,const uint8_t hash[32],const RomBootKeys *keys,uint8_t verified[32]);
void rom_i2c_writeReg_Mask(unsigned block,unsigned host,unsigned address,unsigned high,unsigned low,unsigned value);
