/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <string.h>
#include "bootloader_utility.h"
#include "bootloader_common.h"
#include "flash_map.h"
static esp_ota_select_entry_t records[2];
static unsigned writes,erases,last_copy;
static int error;
uint32_t esp_rom_crc32_le(uint32_t crc,const uint8_t *data,uint32_t length) { crc=~crc;while(length--) { crc^=*data++;for(unsigned bit=0;bit<8;bit++) crc=(crc>>1)^((0u-(crc&1))&0xedb88320u); }return ~crc; }
esp_err_t bootloader_common_read_otadata(const esp_partition_pos_t *partition,esp_ota_select_entry_t *out) { (void)partition;if(error==1) return ESP_FAIL;memcpy(out,records,sizeof(records));return ESP_OK; }
esp_err_t bootloader_flash_erase_sector(size_t sector) { erases++;last_copy=(unsigned)(sector-0x10);if(error==2 || last_copy>1) return ESP_FAIL;memset(records+last_copy,255,sizeof(*records));return ESP_OK; }
esp_err_t bootloader_flash_write(size_t address,void *data,size_t length,bool encrypted) { if(address!=0x10000+last_copy*4096 || last_copy>1 || length!=32 || !encrypted) return ESP_FAIL;writes++;if(error==3) return ESP_FAIL;memcpy(records+last_copy,data,32);return ESP_OK; }
bool esp_flash_encryption_enabled(void) { return true; }
__attribute__((visibility("default"))) void model_selection_reset(int failure) { memset(records,255,sizeof(records));writes=erases=0;error=failure; }
__attribute__((visibility("default"))) void model_selection_record(unsigned copy,uint32_t sequence,unsigned state) { records[copy].ota_seq=sequence;records[copy].ota_state=state;records[copy].crc=bootloader_common_ota_select_crc(records+copy); }
__attribute__((visibility("default"))) int model_selection_load(unsigned slot) { bootloader_state_t state={.app_count=2,.ota_info={0x10000,8192}};return s3_boot_record_slot(&state,slot); }
__attribute__((visibility("default"))) unsigned model_selection_value(unsigned field) { if(field==0) return writes;if(field==1) return erases;if(field==2) { int active=bootloader_common_get_active_otadata(records);return active<0?2:(records[active].ota_seq-1)%2; }return field==3?records[0].ota_seq:field==4?records[1].ota_seq:field==5?records[0].ota_state:records[1].ota_state; }
