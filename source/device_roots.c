/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "authenticator.h"
#include "runtime.h"
#include "device_roots.h"
#include "mmio.h"
#include "soc/system_struct.h"
#include "soc/system_reg.h"
#include "soc/hwcrypto_reg.h"
static unsigned busy;
static int idle(uintptr_t address,unsigned microseconds) { return s3_accelerator_wait(address,UINT32_MAX,0,microseconds); }
static void words(uintptr_t address,const void *input,unsigned n) { const uint8_t *p=input;for(unsigned i=0;i<n;i+=4) { uint32_t word;memcpy(&word,p+i,4);s3_write(address+i,word); } }
static void clear(uintptr_t address,unsigned n) { for(unsigned i=0;i<n;i+=4) s3_write(address+i,0); }
static void enable(unsigned ds) { if(ds) { SYSTEM.perip_clk_en1.crypto_ds_clk_en=1;SYSTEM.perip_rst_en1.crypto_ds_rst=1; }SYSTEM.perip_rst_en1.crypto_ds_rst=0;SYSTEM.perip_clk_en1.crypto_hmac_clk_en=1;SYSTEM.perip_rst_en1.crypto_hmac_rst=1;SYSTEM.perip_rst_en1.crypto_hmac_rst=0;SYSTEM.perip_clk_en1.crypto_sha_clk_en=1;SYSTEM.perip_rst_en1.crypto_sha_rst=1;SYSTEM.perip_rst_en1.crypto_sha_rst=0;if(ds) { SYSTEM.perip_clk_en1.crypto_rsa_clk_en=1;REG_CLR_BIT(SYSTEM_RSA_PD_CTRL_REG,SYSTEM_RSA_MEM_PD);SYSTEM.perip_rst_en1.crypto_rsa_rst=1;SYSTEM.perip_rst_en1.crypto_rsa_rst=0;s3_write(RSA_CONSTANT_TIME_REG,1);s3_write(RSA_SEARCH_OPEN_REG,0); } }
static int configure(S3HmacKey key,unsigned purpose) { if(!idle(HMAC_QUERY_BUSY_REG,1000)) return 0;s3_write(HMAC_SET_START_REG,1);if(!idle(HMAC_QUERY_BUSY_REG,1000)) return 0;s3_write(HMAC_SET_PARA_PURPOSE_REG,purpose);s3_write(HMAC_SET_PARA_KEY_REG,key);s3_write(HMAC_SET_PARA_FINISH_REG,1);return idle(HMAC_QUERY_BUSY_REG,1000) && !s3_read(HMAC_QUERY_ERROR_REG); }
static void disable(unsigned ds) { s3_write(HMAC_SET_INVALIDATE_DS_REG,1);s3_write(HMAC_SET_INVALIDATE_JTAG_REG,1);s3_write(HMAC_SET_RESULT_FINISH_REG,2);clear(HMAC_WDATA_BASE,64);clear(SHA_H_BASE,64);clear(SHA_TEXT_BASE,128);if(ds) { clear(DS_C_BASE,0x640);clear(DS_X_BASE,512);clear(DS_Z_BASE,512);clear(RSA_MEM_M_BLOCK_BASE,2048);SYSTEM.perip_rst_en1.crypto_ds_rst=1;SYSTEM.perip_rst_en1.crypto_rsa_rst=1;REG_SET_BIT(SYSTEM_RSA_PD_CTRL_REG,SYSTEM_RSA_MEM_PD);SYSTEM.perip_clk_en1.crypto_ds_clk_en=0;SYSTEM.perip_clk_en1.crypto_rsa_clk_en=0; }SYSTEM.perip_rst_en1.crypto_hmac_rst=1;SYSTEM.perip_rst_en1.crypto_sha_rst=1;SYSTEM.perip_clk_en1.crypto_hmac_clk_en=0;SYSTEM.perip_clk_en1.crypto_sha_clk_en=0; }
static int block(const uint8_t data[64]) { if(!idle(HMAC_QUERY_BUSY_REG,1000)) return 0;words(HMAC_WDATA_BASE,data,64);s3_write(HMAC_SET_MESSAGE_ONE_REG,1);return idle(HMAC_QUERY_BUSY_REG,1000); }
int s3_root_hmac(S3HmacKey key,const void *input,size_t size,uint8_t output[32]) {
    if(!output) return 0;if(busy || (unsigned)key>S3_HMAC5 || (!input && size) || size>(UINT64_MAX-512)/8 || crypto_fault) { wipe(output,32);return 0; }busy=1;enable(0);int ok=configure(key,8);const uint8_t *p=input;size_t remaining=size;uint8_t data[64]={0};
    while(ok && remaining>=64) { ok=block(p);p+=64;remaining-=64;if(ok && remaining>=64) s3_write(HMAC_SET_MESSAGE_ING_REG,1); }
    if(ok) { if(remaining) memcpy(data,p,remaining);data[remaining]=0x80;if(remaining>=56) { s3_write(HMAC_SET_MESSAGE_ING_REG,1);ok=block(data);wipe(data,64); }uint64_t bits=(uint64_t)size*8+512;for(unsigned i=0;i<8;i++) data[63-i]=bits>>(8*i);if(size>=56) s3_write(HMAC_SET_MESSAGE_PAD_REG,1);if(ok) ok=block(data);if(ok && size<56) s3_write(HMAC_ONE_BLOCK_REG,1);ok=ok && idle(HMAC_QUERY_BUSY_REG,1000); }
    if(ok) for(unsigned i=0;i<8;i++) { uint32_t word=s3_read(HMAC_RDATA_BASE+4*i);memcpy(output+4*i,&word,4); }wipe(data,64);disable(0);busy=0;if(!ok) { wipe(output,32);crypto_fault=1; }s3_accelerator_progress();return ok;
}
int s3_root_sign(const void *message,const S3DsKey *key,S3HmacKey id,void *signature) {
    if(!message || !key || !signature || busy || (unsigned)id>S3_HMAC5 || key->rsa_length<31 || key->rsa_length>127 || ((key->rsa_length+1)%32) || crypto_fault) return 0;busy=1;enable(1);int hardware=configure(id,7),ok=hardware;unsigned n=4*(key->rsa_length+1);
    if(ok) { s3_write(DS_SET_START_REG,1);hardware=idle(DS_QUERY_BUSY_REG,5000);ok=hardware && !s3_read(DS_QUERY_KEY_WRONG_REG); }if(ok) { words(DS_C_BASE,key->c,sizeof(key->c));words(DS_IV_BASE,key->iv,16);words(DS_X_BASE,message,n);s3_write(DS_SET_ME_REG,1);hardware=idle(DS_QUERY_BUSY_REG,5000000);ok=hardware && !s3_read(DS_QUERY_CHECK_REG); }if(ok) for(unsigned i=0;i<n;i+=4) { uint32_t word=s3_read(DS_Z_BASE+i);memcpy((uint8_t *)signature+i,&word,4); }s3_write(DS_SET_FINISH_REG,1);hardware=idle(DS_QUERY_BUSY_REG,5000) && hardware;ok=ok && hardware;disable(1);busy=0;if(!ok) wipe(signature,n);if(!hardware) crypto_fault=1;s3_accelerator_progress();return ok;
}
