/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <string.h>
#include "layout.h"
#include "bootloader_utility.h"
#include "flash_map.h"
bool s3_boot_partition_layout(const esp_partition_info_t *parts,unsigned count) {
    static const esp_partition_info_t expected[]={
        {.magic=0x50aa,.type=1,.subtype=0,.pos={OTA_DATA_BASE,0x2000},.label="otadata"},
        {.magic=0x50aa,.type=0,.subtype=16,.pos={APP_BASE,APP_SIZE},.label="ota_0"},
        {.magic=0x50aa,.type=0,.subtype=17,.pos={APP_SECOND_BASE,APP_SIZE},.label="ota_1"},
        {.magic=0x50aa,.type=1,.subtype=0x40,.pos={STORE_BASE,STORE_END-STORE_BASE},.label="credentials",.flags=1},
        {.magic=0x50aa,.type=1,.subtype=0x42,.pos={VAULT_BASE,VAULT_SIZE},.label="vault",.flags=1},
        {.magic=0x50aa,.type=1,.subtype=0x41,.pos={OBJECT_BASE,OBJECT_SIZE},.label="objects",.flags=1}
    };
    _Static_assert(sizeof(esp_partition_info_t)==32,"partition record size");
    return parts && count==6 && !memcmp(parts,expected,sizeof(expected));
}
bool bootloader_utility_load_partition_table(bootloader_state_t *state) {
    if(!state) return false;
    memset(state,0,sizeof(*state));const esp_partition_info_t *parts=bootloader_mmap(PARTITION_TABLE_BASE,ESP_PARTITION_TABLE_MAX_LEN);
    if(!parts) return false;
    int count=0;bool ok=esp_partition_table_verify(parts,true,&count)==ESP_OK && count==6 && s3_boot_partition_layout(parts,(unsigned)count);
    if(ok) { state->ota_info=parts[0].pos;state->ota[0]=parts[1].pos;state->ota[1]=parts[2].pos;state->app_count=2; }
    bootloader_munmap(parts);return ok;
}
