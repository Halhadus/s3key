/* SPDX-FileCopyrightText: 2020-2026 Espressif Systems (Shanghai) CO LTD
 * SPDX-License-Identifier: Apache-2.0
 * Modified for S3Key: fixed two-slot selection and authenticated fallback publication.
 */
#include <string.h>
#include "bootloader_utility.h"
#include "bootloader_common.h"
#include "flash_map.h"
#include "esp_rom_crc.h"
#include "esp_flash_encrypt.h"
#include "layout.h"
uint32_t bootloader_common_ota_select_crc(const esp_ota_select_entry_t *s)
{
    return esp_rom_crc32_le(UINT32_MAX, (uint8_t*)&s->ota_seq, 4);
}

bool bootloader_common_ota_select_invalid(const esp_ota_select_entry_t *s)
{
    return !s->ota_seq || s->ota_seq==UINT32_MAX || (s->ota_state!=ESP_OTA_IMG_NEW && s->ota_state!=ESP_OTA_IMG_PENDING_VERIFY && s->ota_state!=ESP_OTA_IMG_VALID && s->ota_state!=ESP_OTA_IMG_UNDEFINED);
}

bool bootloader_common_ota_select_valid(const esp_ota_select_entry_t *s)
{
    return bootloader_common_ota_select_invalid(s) == false && s->crc == bootloader_common_ota_select_crc(s);
}

int bootloader_common_get_active_otadata(esp_ota_select_entry_t *two_otadata)
{
    if (two_otadata == NULL) {
        return -1;
    }
    bool valid_two_otadata[2];
    for(unsigned i=0;i<2;i++) valid_two_otadata[i]=bootloader_common_ota_select_valid(&two_otadata[i]) && !s3_boot_slot_rejected(two_otadata,(two_otadata[i].ota_seq-1)%2);
    return bootloader_common_select_otadata(two_otadata, valid_two_otadata, true);
}

int bootloader_common_select_otadata(const esp_ota_select_entry_t *records,bool *valid,bool highest) {
    if(!records || !valid) return -1;
    if(valid[0] && valid[1]) return (highest?records[1].ota_seq>records[0].ota_seq:records[1].ota_seq<records[0].ota_seq)?1:0;
    return valid[0]?0:valid[1]?1:-1;
}

static int publish(const bootloader_state_t *state,unsigned copy,const esp_ota_select_entry_t *record) {
    uint32_t address=state->ota_info.offset+4096*copy;
    return bootloader_flash_erase_sector(address/4096)==ESP_OK && bootloader_flash_write(address,(void *)record,sizeof(*record),esp_flash_encryption_enabled())==ESP_OK;
}
static int slot_record(const esp_ota_select_entry_t records[2],unsigned slot) {
    int latest=-1;
    for(unsigned i=0;i<2;i++) if(records[i].ota_seq && records[i].ota_seq!=UINT32_MAX && (!bootloader_common_ota_select_invalid(&records[i]) || records[i].ota_state==ESP_OTA_IMG_INVALID || records[i].ota_state==ESP_OTA_IMG_ABORTED) && (records[i].ota_seq-1)%2==slot && records[i].crc==bootloader_common_ota_select_crc(&records[i]) && (latest<0 || records[i].ota_seq>records[latest].ota_seq)) latest=i;
    return latest;
}
bool s3_boot_slot_rejected(const esp_ota_select_entry_t records[2],unsigned slot) {
    int latest=slot_record(records,slot);
    return latest>=0 && (records[latest].ota_state==ESP_OTA_IMG_INVALID || records[latest].ota_state==ESP_OTA_IMG_ABORTED);
}
int s3_boot_record_slot(const bootloader_state_t *state,unsigned slot) {
    if(!state || state->app_count!=2 || slot>=2 || state->ota_info.offset!=OTA_DATA_BASE) return 0;
    esp_ota_select_entry_t records[2];if(bootloader_common_read_otadata(&state->ota_info,records)!=ESP_OK) return 0;
    if(s3_boot_slot_rejected(records,slot)) return 0;
    int active=bootloader_common_get_active_otadata(records);
    if(active>=0 && (records[active].ota_seq-1)%2==slot) { if(records[active].ota_state!=ESP_OTA_IMG_NEW) return 1;records[active].ota_state=ESP_OTA_IMG_PENDING_VERIFY;return publish(state,(unsigned)active,&records[active]); }
    if(active>=0 && bootloader_common_ota_select_valid(&records[active^1]) && (records[active^1].ota_seq-1)%2==slot) {
        records[active].ota_state=ESP_OTA_IMG_INVALID;if(!publish(state,(unsigned)active,&records[active])) return 0;
        if(records[active^1].ota_state!=ESP_OTA_IMG_NEW) { return 1; }records[active^1].ota_state=ESP_OTA_IMG_PENDING_VERIFY;return publish(state,(unsigned)(active^1),&records[active^1]);
    }
    uint32_t sequence=active<0?slot+1:records[active].ota_seq+1;if(!sequence || sequence==UINT32_MAX) return 0;
    if((sequence-1)%2!=slot && ++sequence==UINT32_MAX) return 0;
    esp_ota_select_entry_t next;memset(&next,255,sizeof(next));next.ota_seq=sequence;next.ota_state=ESP_OTA_IMG_VALID;next.crc=bootloader_common_ota_select_crc(&next);
    int other=slot_record(records,slot^1);
    return publish(state,active>=0?(unsigned)(active^1):other==0?1:0,&next);
}
