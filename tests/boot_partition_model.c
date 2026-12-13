/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "bootloader_utility.h"
#include "flash_map.h"
#include <string.h>
static uint8_t table[ESP_PARTITION_TABLE_MAX_LEN];
static int verify_error,entries=5,maps,unmaps;
static bootloader_state_t state;
const void *bootloader_mmap(uint32_t address,uint32_t size) { if(address!=0xf000 || size!=sizeof(table)) return 0;maps++;return table; }
void bootloader_munmap(const void *address) { if(address==table) unmaps++; }
esp_err_t esp_partition_table_verify(const esp_partition_info_t *parts,bool log_errors,int *count) { (void)parts;(void)log_errors;*count=entries;return verify_error; }
int model_partitions(const void *data,unsigned size,int error,int count) { if(size!=sizeof(table)) return -1;memcpy(table,data,size);memset(&state,0xff,sizeof(state));verify_error=error;entries=count;maps=unmaps=0;return bootloader_utility_load_partition_table(&state); }
unsigned model_partition_state(unsigned i) { unsigned values[]={state.app_count,state.ota_info.offset,state.ota[0].offset,state.ota[1].offset,maps,unmaps};return i<6?values[i]:0; }
