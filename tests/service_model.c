/* SPDX-License-Identifier: GPL-3.0-or-later. Native platform substitutions only. */
#include "authenticator.h"
#include "crypto_service.h"
#include <openssl/rand.h>
#include <stdlib.h>
int crypto_fault;
int random_bytes(void *out,unsigned n) { return RAND_bytes(out,n)==1; }
void platform_poll(void) {}
void stack_clear_unused(void) {}
void hash256(const void *p,unsigned n,uint8_t out[32]) { if(!s3_digest(MBEDTLS_MD_SHA256,p,n,out)) crypto_fault=1; }
void hmac256(const void *key,unsigned kn,const void *p,unsigned n,uint8_t out[32]) { if(!s3_hmac(MBEDTLS_MD_SHA256,key,kn,p,n,out)) crypto_fault=1; }
int p256_public(const uint8_t d[32],uint8_t q[64]) { return s3_ec_public(1,d,q); }
int p256_ecdh(const uint8_t d[32],const uint8_t q[64],uint8_t z[32]) { return s3_ecdh(1,d,q,z); }
void *model_rsa_new(unsigned bits) { mbedtls_rsa_context *k=calloc(1,sizeof(*k));if(k) { mbedtls_rsa_init(k);if(!s3_rsa_generate(k,bits)) { mbedtls_rsa_free(k);free(k);return 0; } }return k; }
void model_rsa_free(mbedtls_rsa_context *k) { mbedtls_rsa_free(k);free(k); }
int model_rsa_export(mbedtls_rsa_context *k,uint8_t out[1032]) { memset(out,0,1032);size_t z=mbedtls_rsa_get_len(k);return !mbedtls_rsa_export_raw(k,out,z,0,0,0,0,out+512,z,out+1024,8); }
