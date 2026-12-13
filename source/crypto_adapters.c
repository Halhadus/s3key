/* SPDX-License-Identifier: GPL-3.0-or-later. ESP32-S3 crypto adapters. */
#include "authenticator.h"
#include "crypto_adapters.h"
#include "crypto_service.h"
int s3_efuse_hmac(S3HmacKey key,const void *in,size_t n,uint8_t out[32]) { int ok=!crypto_fault && s3_root_hmac(key,in,n,out);if(!ok) wipe(out,32);return ok; }
int s3_ds_sign(const S3DsKey *key,S3HmacKey id,const void *message,void *sig) { return !crypto_fault && key && key->rsa_length>=31 && key->rsa_length<=127 && s3_root_sign(message,key,id,sig); }

#include "mbedtls/sha512.h"
#include "runtime.h"
int s3_sha512_t(unsigned bits,const void *input,size_t n,uint8_t *out) { if(!bits || bits>=512 || bits==384 || bits%8 || crypto_fault) return 0;mbedtls_sha512_context c;uint8_t full[64]={0};char name[12];unsigned z=8;memcpy(name,"SHA-512/",8);if(bits>=100) name[z++]='0'+bits/100;if(bits>=10) name[z++]='0'+bits/10%10;name[z++]='0'+bits%10;mbedtls_sha512_init(&c);int r=mbedtls_sha512_starts(&c,0);for(unsigned i=0;i<8;i++) c.MBEDTLS_PRIVATE(state)[i]^=UINT64_C(0xa5a5a5a5a5a5a5a5);if(!r) r=mbedtls_sha512_update(&c,(const uint8_t *)name,z);if(!r) r=mbedtls_sha512_finish(&c,full);mbedtls_sha512_free(&c);mbedtls_sha512_init(&c);if(!r) r=mbedtls_sha512_starts(&c,0);for(unsigned i=0;i<8;i++) { uint64_t v=0;for(unsigned j=0;j<8;j++) v=v<<8|full[8*i+j];c.MBEDTLS_PRIVATE(state)[i]=v; }if(!r) r=mbedtls_sha512_update(&c,input,n);if(!r) r=mbedtls_sha512_finish(&c,full);if(!r) memcpy(out,full,bits/8);else wipe(out,bits/8);mbedtls_sha512_free(&c);wipe(full,64);return !r; }
void platform_crypto_cleanup(void) { s3_crypto_cleanup();stack_clear_unused(); }

int s3_ds_sign_sha256(const S3DsKey *key,S3HmacKey id,mbedtls_rsa_context *pub,int pss,const uint8_t hash[32],uint8_t *sig) { uint8_t encoded[512],message[512],raw[512];unsigned n=key?(key->rsa_length+1)*4:0;if(!n || n>512 || n!=mbedtls_rsa_get_len(pub)) return 0;int ok=s3_rsa_encode_sha256(n*8,pss,hash,encoded);if(ok) { for(unsigned i=0;i<n;i++) message[i]=encoded[n-1-i];ok=s3_ds_sign(key,id,message,raw); }if(ok) { for(unsigned i=0;i<n;i++) sig[i]=raw[n-1-i];mbedtls_rsa_set_padding(pub,pss?MBEDTLS_RSA_PKCS_V21:MBEDTLS_RSA_PKCS_V15,MBEDTLS_MD_SHA256);ok=!(pss?mbedtls_rsa_rsassa_pss_verify(pub,MBEDTLS_MD_SHA256,32,hash,sig):mbedtls_rsa_rsassa_pkcs1_v15_verify(pub,MBEDTLS_MD_SHA256,32,hash,sig)); }if(!ok) wipe(sig,n);wipe(encoded,sizeof(encoded));wipe(message,sizeof(message));wipe(raw,sizeof(raw));return ok; }
