/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "esp_efuse.h"
#include "esp_efuse_table.h"
static unsigned missing_block,missing_check,resets,writes,write_failure;
static const esp_efuse_desc_t serial={1},otg={2};
const esp_efuse_desc_t *ESP_EFUSE_DIS_USB_SERIAL_JTAG_DOWNLOAD_MODE[]={&serial,0};
const esp_efuse_desc_t *ESP_EFUSE_DIS_USB_OTG_DOWNLOAD_MODE[]={&otg,0};
static const unsigned purposes[]={8,7,2,3};
void bootloader_after_init(void);
void model_guard(unsigned block,unsigned check) { missing_block=block;missing_check=check;resets=writes=write_failure=0;bootloader_after_init(); }
unsigned guard_resets(void) { return resets; }
unsigned guard_writes(void) { return writes; }
void model_guard_failure(unsigned field) { missing_block=missing_check=resets=writes=0;write_failure=field;bootloader_after_init(); }
int esp_efuse_write_field_bit(const esp_efuse_desc_t *field[]) { writes++;return field[0]->id==write_failure?-1:ESP_OK; }
esp_efuse_purpose_t esp_efuse_get_key_purpose(esp_efuse_block_t b) { return b==missing_block && missing_check==1?0:purposes[b]; }
bool esp_efuse_get_key_dis_read(esp_efuse_block_t b) { return b!=missing_block || missing_check!=2; }
bool esp_efuse_get_key_dis_write(esp_efuse_block_t b) { return b!=missing_block || missing_check!=3; }
bool esp_efuse_get_keypurpose_dis_write(esp_efuse_block_t b) { return b!=missing_block || missing_check!=4; }
void bootloader_reset(void) { resets++; }
