/* SPDX-License-Identifier: GPL-3.0-or-later. ESP32-S3 crypto adapters. */
#include "key.h"
#include "hardware_crypto.h"
#include "crypto_service.h"
static int rng(void *p,unsigned char *out,size_t n) { (void)p;return random_bytes(out,n)?0:-1; }
int s3_hardware_hash(mbedtls_md_type_t type,const void *in,size_t n,uint8_t *out) { if(type!=MBEDTLS_MD_SHA1 && type!=MBEDTLS_MD_SHA224 && type!=MBEDTLS_MD_SHA256 && type!=MBEDTLS_MD_SHA384 && type!=MBEDTLS_MD_SHA512) return 0;const mbedtls_md_info_t *md=mbedtls_md_info_from_type(type);return md && !crypto_fault && !mbedtls_md(md,in,n,out); }
int s3_efuse_hmac(hmac_key_id_t key,const void *in,size_t n,uint8_t out[32]) { int ok=!crypto_fault && esp_hmac_calculate(key,in,n,out)==ESP_OK;if(!ok) wipe(out,32);return ok; }
int s3_ds_sign(const esp_ds_data_t *key,hmac_key_id_t id,const void *message,void *sig) { return !crypto_fault && key && key->rsa_length>=ESP_DS_RSA_1024 && key->rsa_length<=ESP_DS_RSA_4096 && esp_ds_sign(message,key,id,sig)==ESP_OK; }
int s3_rsa_sign(mbedtls_rsa_context *key,const uint8_t hash[32],uint8_t *sig) { return s3_rsa_signature(key,1,MBEDTLS_MD_SHA256,hash,32,sig); }
int s3_rsa_decrypt(mbedtls_rsa_context *key,const uint8_t *in,void *out,size_t capacity,size_t *n) { return s3_rsa_decipher(key,1,MBEDTLS_MD_SHA256,0,0,in,out,capacity,n); }

#include "mbedtls/sha512.h"
#include "sha/sha_core.h"
#include "aes/esp_aes.h"
#include "hal/aes_hal.h"
#include "hal/mpi_ll.h"
#include "bignum_impl.h"
int s3_sha512_t(unsigned bits,const void *input,size_t n,uint8_t *out) { if(!bits || bits>=512 || bits==384 || bits%8 || crypto_fault) return 0;mbedtls_sha512_context c;uint8_t full[64];mbedtls_sha512_init(&c);int r=mbedtls_sha512_starts(&c,0);if(!r) { esp_sha512_set_mode(&c,bits==224?SHA2_512224:bits==256?SHA2_512256:SHA2_512T);esp_sha512_set_t(&c,bits);r=mbedtls_sha512_update(&c,input,n); }if(!r) r=mbedtls_sha512_finish(&c,full);if(!r) memcpy(out,full,bits/8);else wipe(out,bits/8);mbedtls_sha512_free(&c);wipe(full,64);return !r; }
void platform_crypto_cleanup(void) { static const uint8_t zero[64]={0};esp_aes_acquire_hardware();aes_hal_setkey(zero,32,ESP_AES_ENCRYPT);esp_aes_release_hardware();esp_mpi_enable_hardware_hw_op();for(unsigned i=MPI_PARAM_X;i<=MPI_PARAM_M;i++) mpi_ll_write_to_mem_block(i,0,0,0,128);esp_mpi_disable_hardware_hw_op();esp_sha_acquire_hardware();esp_sha_write_digest_state(SHA2_512,(void *)zero);esp_sha_release_hardware();stack_clear_unused(); }

int s3_ds_sign_sha256(const esp_ds_data_t *key,hmac_key_id_t id,mbedtls_rsa_context *pub,int pss,const uint8_t hash[32],uint8_t *sig) { uint8_t encoded[512],message[512],raw[512];unsigned n=key?(key->rsa_length+1)*4:0;if(!n || n>512 || n!=mbedtls_rsa_get_len(pub)) return 0;int ok=s3_rsa_encode_sha256(n*8,pss,hash,encoded);if(ok) { for(unsigned i=0;i<n;i++) message[i]=encoded[n-1-i];ok=s3_ds_sign(key,id,message,raw); }if(ok) { for(unsigned i=0;i<n;i++) sig[i]=raw[n-1-i];mbedtls_rsa_set_padding(pub,pss?MBEDTLS_RSA_PKCS_V21:MBEDTLS_RSA_PKCS_V15,MBEDTLS_MD_SHA256);ok=!(pss?mbedtls_rsa_rsassa_pss_verify(pub,MBEDTLS_MD_SHA256,32,hash,sig):mbedtls_rsa_rsassa_pkcs1_v15_verify(pub,MBEDTLS_MD_SHA256,32,hash,sig)); }if(!ok) wipe(sig,n);wipe(encoded,sizeof(encoded));wipe(message,sizeof(message));wipe(raw,sizeof(raw));return ok; }
