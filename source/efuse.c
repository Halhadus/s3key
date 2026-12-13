/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "runtime.h"
#include "rom_api.h"
#include "mmio.h"
#include "soc/efuse_reg.h"
uint32_t s3_efuse_field(unsigned block,unsigned bit,unsigned width) { if(block>3 || !width || width>32 || bit+width>256) s3_panic();uintptr_t address=(block?ets_efuse_get_read_register_address(block):EFUSE_RD_WR_DIS_REG)+(bit/32)*4;uint64_t value=s3_read(address);if((bit&31)+width>32) value|=(uint64_t)s3_read(address+4)<<32;return (uint32_t)(value>>(bit&31))&(width==32?UINT32_MAX:(1u<<width)-1); }
int s3_security_check(void) {
    static const unsigned purpose[4]={8,7,2,3};for(unsigned i=0;i<4;i++) if(ets_efuse_get_key_purpose(4+i)!=(int)purpose[i] || !s3_efuse_field(0,32+i,1) || !s3_efuse_field(0,23+i,1) || !s3_efuse_field(0,8+i,1)) return 0;
    return ets_efuse_secure_boot_enabled() && ets_efuse_cache_encryption_enabled() && s3_efuse_field(0,82,3)==7 && s3_efuse_field(0,42,1) && s3_efuse_field(0,43,1) && s3_efuse_field(0,52,1) && s3_efuse_field(0,51,1) && s3_efuse_field(0,118,1) && !s3_efuse_field(0,128,1) && s3_efuse_field(0,133,1) && s3_efuse_field(0,132,1) && s3_efuse_field(0,159,1);
}
