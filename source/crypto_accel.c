/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "authenticator.h"
#include "runtime.h"
#include "rom_api.h"
#include "mmio.h"
#include "soc/system_struct.h"
#include "soc/hwcrypto_reg.h"
#include "mbedtls/aes.h"
#include "mbedtls/sha1.h"
#include "mbedtls/sha256.h"
#include "mbedtls/sha512.h"
#include "bearssl_block.h"
static unsigned busy;
static int acquire(void) { if(busy || crypto_fault) return 0;busy=1;return 1; }
static void release(int ok) { if(!ok) crypto_fault=1;busy=0;s3_accelerator_progress(); }
static int idle(uintptr_t address,uint32_t mask,uint32_t expected,unsigned us) { uint64_t end=s3_time_us()+us;do { if((s3_read(address)&mask)==expected) return 1; }while(s3_time_us()<end);return 0; }
static void clear_words(uintptr_t address,unsigned count) { for(unsigned i=0;i<count;i++) s3_write(address+4*i,0); }
static void aes_enable(void) { SYSTEM.perip_clk_en1.crypto_aes_clk_en=1;SYSTEM.perip_rst_en1.crypto_aes_rst=1;SYSTEM.perip_rst_en1.crypto_aes_rst=0;SYSTEM.perip_rst_en1.crypto_ds_rst=0; }
static void aes_disable(void) { clear_words(AES_KEY_BASE,8);clear_words(AES_TEXT_IN_BASE,8);clear_words(AES_IV_BASE,4);SYSTEM.perip_rst_en1.crypto_aes_rst=1;SYSTEM.perip_clk_en1.crypto_aes_clk_en=0; }
int mbedtls_aes_setkey_enc(mbedtls_aes_context *c,const unsigned char *key,unsigned bits) { if(!c || !key || (bits!=128 && bits!=192 && bits!=256)) return MBEDTLS_ERR_AES_INVALID_KEY_LENGTH;memset(c,0,sizeof(*c));c->nr=(bits/32)+6;memcpy(c->buf,key,bits/8);return 0; }
int mbedtls_aes_setkey_dec(mbedtls_aes_context *c,const unsigned char *key,unsigned bits) { return mbedtls_aes_setkey_enc(c,key,bits); }
static int aes_block(mbedtls_aes_context *c,const unsigned char in[16],unsigned char out[16],int encrypt) {
    if(!c || !in || !out || (c->nr!=10 && c->nr!=12 && c->nr!=14) || !acquire()) return MBEDTLS_ERR_AES_BAD_INPUT_DATA;unsigned bytes=(c->nr-6)*4;int ok=1;
    if(bytes==24) { uint8_t block[16],iv[16]={0};memcpy(block,in,16);if(encrypt) { br_aes_ct_cbcenc_keys key;br_aes_ct_cbcenc_init(&key,c->buf,bytes);br_aes_ct_cbcenc_run(&key,iv,block,16);wipe(&key,sizeof(key)); }else { br_aes_ct_cbcdec_keys key;br_aes_ct_cbcdec_init(&key,c->buf,bytes);br_aes_ct_cbcdec_run(&key,iv,block,16);wipe(&key,sizeof(key)); }memcpy(out,block,16);wipe(block,16);wipe(iv,16); }
    else { aes_enable();for(unsigned i=0;i<bytes/4;i++) s3_write(AES_KEY_BASE+4*i,c->buf[i]);s3_write(AES_MODE_REG,(encrypt?0:4)+bytes/8-2);s3_write(AES_DMA_ENABLE_REG,0);for(unsigned i=0;i<4;i++) { uint32_t v;memcpy(&v,in+4*i,4);s3_write(AES_TEXT_IN_BASE+4*i,v); }s3_write(AES_TRIGGER_REG,1);ok=idle(AES_STATE_REG,3,0,1000);if(ok) for(unsigned i=0;i<4;i++) { uint32_t v=s3_read(AES_TEXT_OUT_BASE+4*i);memcpy(out+4*i,&v,4); }aes_disable(); }
    if(!ok) wipe(out,16);release(ok);return ok?0:MBEDTLS_ERR_AES_BAD_INPUT_DATA;
}
int mbedtls_internal_aes_encrypt(mbedtls_aes_context *c,const unsigned char in[16],unsigned char out[16]) { return aes_block(c,in,out,1); }
int mbedtls_internal_aes_decrypt(mbedtls_aes_context *c,const unsigned char in[16],unsigned char out[16]) { return aes_block(c,in,out,0); }
static int sha_block(unsigned mode,void *state,unsigned words,const uint8_t *input,unsigned length,int wide) {
    if(!acquire()) return -1;SYSTEM.perip_clk_en1.crypto_sha_clk_en=1;SYSTEM.perip_rst_en1.crypto_sha_rst=1;SYSTEM.perip_rst_en1.crypto_sha_rst=0;SYSTEM.perip_rst_en1.crypto_ds_rst=0;SYSTEM.perip_rst_en1.crypto_hmac_rst=0;s3_write(SHA_MODE_REG,mode);
    uint32_t encoded[16];if(wide) for(unsigned i=0;i<words/2;i++) { uint64_t v=((uint64_t *)state)[i];encoded[2*i]=__builtin_bswap32(v>>32);encoded[2*i+1]=__builtin_bswap32(v); }else for(unsigned i=0;i<words;i++) encoded[i]=__builtin_bswap32(((uint32_t *)state)[i]);for(unsigned i=0;i<words;i++) s3_write(SHA_H_BASE+4*i,encoded[i]);for(unsigned i=0;i<length/4;i++) { uint32_t v;memcpy(&v,input+4*i,4);s3_write(SHA_TEXT_BASE+4*i,v); }s3_write(SHA_CONTINUE_REG,1);int ok=idle(SHA_BUSY_REG,1,0,1000);
    if(ok) { for(unsigned i=0;i<words;i++) { encoded[i]=__builtin_bswap32(s3_read(SHA_H_BASE+4*i)); }if(wide) for(unsigned i=0;i<words/2;i++) ((uint64_t *)state)[i]=(uint64_t)encoded[2*i]<<32|encoded[2*i+1];else memcpy(state,encoded,words*4); }
    clear_words(SHA_H_BASE,16);clear_words(SHA_TEXT_BASE,32);SYSTEM.perip_rst_en1.crypto_sha_rst=1;SYSTEM.perip_clk_en1.crypto_sha_clk_en=0;wipe(encoded,sizeof(encoded));release(ok);return ok?0:-1;
}
int mbedtls_internal_sha1_process(mbedtls_sha1_context *c,const unsigned char block[64]) { return sha_block(0,c->state,5,block,64,0); }
int mbedtls_internal_sha256_process(mbedtls_sha256_context *c,const unsigned char block[64]) { return sha_block(2,c->state,8,block,64,0); }
int mbedtls_internal_sha512_process(mbedtls_sha512_context *c,const unsigned char block[128]) { return sha_block(4,c->state,16,block,128,1); }
void s3_crypto_cleanup(void) { if(busy) return;busy=1;aes_enable();aes_disable();SYSTEM.perip_clk_en1.crypto_sha_clk_en=1;SYSTEM.perip_rst_en1.crypto_sha_rst=0;clear_words(SHA_H_BASE,16);clear_words(SHA_TEXT_BASE,32);SYSTEM.perip_rst_en1.crypto_sha_rst=1;SYSTEM.perip_clk_en1.crypto_sha_clk_en=0;extern void s3_mpi_cleanup(void);s3_mpi_cleanup();busy=0; }
