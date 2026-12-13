/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "esp_efuse.h"
static inline int s3_roots_provisioned(void) {
    static const esp_efuse_purpose_t purposes[]={ESP_EFUSE_KEY_PURPOSE_HMAC_UP,ESP_EFUSE_KEY_PURPOSE_HMAC_DOWN_DIGITAL_SIGNATURE,ESP_EFUSE_KEY_PURPOSE_XTS_AES_256_KEY_1,ESP_EFUSE_KEY_PURPOSE_XTS_AES_256_KEY_2};
    for(unsigned i=0;i<4;i++) { esp_efuse_block_t block=EFUSE_BLK_KEY0+i;if(esp_efuse_get_key_purpose(block)!=purposes[i] || !esp_efuse_get_key_dis_read(block) || !esp_efuse_get_key_dis_write(block) || !esp_efuse_get_keypurpose_dis_write(block)) return 0; }
    return 1;
}
