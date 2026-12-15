/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "authenticator.h"
#include "image.h"
#include "rom_api.h"
#include <openssl/sha.h>
#include <openssl/rsa.h>
#include <openssl/evp.h>
static uint8_t flash[0x400000],trust[32];
static unsigned running,erases,programs,polls;
int crypto_fault;
uint32_t s3_image_address(void) { return running; }
void model_image_reset(void) { image_abort(1);memset(flash,255,sizeof(flash));running=APP_BASE;erases=programs=polls=0; }
void model_image_running(unsigned address) { running=address; }
void model_image_trust(const void *digest) { memcpy(trust,digest,32); }
unsigned model_image_count(unsigned op) { return op==2?polls:op?programs:erases; }
void platform_poll(void) { polls++; }
int s3_flash_read(uint32_t address,void *out,size_t n,int decrypt) { if(address>sizeof(flash) || n>sizeof(flash)-address) return 0;for(size_t i=0;i<n;i++) ((uint8_t *)out)[i]=flash[address+i]^(decrypt?0xa5:0);return 1; }
int s3_flash_write(uint32_t address,const void *input,size_t n,int encrypt) { if(address>sizeof(flash) || n>sizeof(flash)-address || address%16 || n%16) return 0;for(size_t i=0;i<n;i++) if(flash[address+i]!=255) return 0;for(size_t i=0;i<n;i++) flash[address+i]=((const uint8_t *)input)[i]^(encrypt?0xa5:0);programs++;return 1; }
int s3_flash_erase(uint32_t address,size_t n) { if(address>sizeof(flash) || n>sizeof(flash)-address || address%4096 || n%4096) return 0;memset(flash+address,255,n);erases++;return 1; }
void s3_reset(void) { abort(); }
int ets_secure_boot_read_key_digests(RomBootKeys *keys) { memset(keys,0,sizeof(*keys));keys->digest[0]=trust;return 0; }
uint32_t ets_secure_boot_verify_signature(const void *input,const uint8_t hash[32],const RomBootKeys *keys,uint8_t verified[32]) { const uint8_t *b=input;for(unsigned index=0;index<3;index++,b+=1216) { if(memcmp(b,"\xe7\2\0\0",4) || memcmp(hash,b+4,32) || le32(b+1196)!=~crc32_update(UINT32_MAX,b,1196)) continue;uint8_t digest[32],signature[384],message[384];SHA256(b+36,776,digest);if(!keys->digest[0] || memcmp(digest,keys->digest[0],32) || keys->revoke) continue;RSA *rsa=RSA_new();RSA_set0_key(rsa,BN_lebin2bn(b+36,384,0),BN_lebin2bn(b+420,4,0),0);for(unsigned i=0;i<384;i++) signature[i]=b[812+383-i];int ok=RSA_public_decrypt(384,signature,message,rsa,RSA_NO_PADDING)==384 && RSA_verify_PKCS1_PSS_mgf1(rsa,hash,EVP_sha256(),EVP_sha256(),message,32)==1;RSA_free(rsa);if(ok) { memcpy(verified,hash,32);return 0x3a5a5aa5; } }return 0; }
void model_image_record(unsigned copy,uint32_t sequence,unsigned state) { uint8_t record[32];memset(record,255,sizeof(record));putle32(record,sequence);putle32(record+24,state);putle32(record+28,~crc32_update(0,record,4));s3_flash_erase(OTA_DATA_BASE+copy*4096,4096);s3_flash_write(OTA_DATA_BASE+copy*4096,record,sizeof(record),1); }
