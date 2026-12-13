/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../source/bootloader/esp_efuse_utility_common.c"
__attribute__((visibility("default"))) uint32_t model_mask(unsigned count,unsigned shift) { return get_mask(count,shift); }
__attribute__((visibility("default"))) uint32_t model_count(unsigned start,unsigned count,uint32_t previous,size_t *remaining) { return set_cnt_in_reg(start,count,previous,remaining); }
const esp_efuse_range_addr_t range_read_addr_blocks[EFUSE_BLK_MAX] = {0};
const esp_efuse_range_addr_t range_write_addr_blocks[EFUSE_BLK_MAX] = {0};
int esp_efuse_get_field_size(const esp_efuse_desc_t *field[]) { int bits=0;for(unsigned i=0;field[i];i++)bits+=field[i]->bit_count;return bits; }
static esp_err_t collect_field(unsigned reg,esp_efuse_block_t block,int start,int count,void *out,int *bits) { (void)reg;(void)block;(void)start;*(unsigned*)out=(*(unsigned*)out<<8)|count;*bits+=count;return ESP_OK; }
__attribute__((visibility("default"))) int model_fields(unsigned *out) { const esp_efuse_desc_t part[3]={{EFUSE_BLK1,0,3},{EFUSE_BLK1,255,8},{EFUSE_BLK1,32,5}};const esp_efuse_desc_t *fields[]={&part[0],&part[2],NULL};*out=0;return esp_efuse_utility_process(fields,out,8,collect_field); }
