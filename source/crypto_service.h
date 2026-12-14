/* SPDX-License-Identifier: GPL-3.0-or-later. Internal crypto API. */
#pragma once
#include "mbedtls/ecp.h"
#include "mbedtls/rsa.h"
#include "mbedtls/md.h"
enum { S3_EC_P256=1,S3_EC_K256,S3_EC_P384,S3_EC_P521,S3_EC_BP256,S3_EC_BP384,S3_EC_BP512 };
enum { S3_AES_ECB=1,S3_AES_CBC,S3_AES_CTR,S3_AES_CFB128,S3_AES_CFB8,S3_AES_OFB };
unsigned s3_ec_size(unsigned curve);
int s3_ec_generate(unsigned curve,uint8_t *private_key,uint8_t *public_key);
int s3_ec_public(unsigned curve,const uint8_t *private_key,uint8_t *public_key);
int s3_ec_sign(unsigned curve,const uint8_t *private_key,const uint8_t *hash,size_t hash_size,uint8_t *signature);
int s3_ec_verify(unsigned curve,const uint8_t *public_key,const uint8_t *hash,size_t hash_size,const uint8_t *signature);
int s3_ecdh(unsigned curve,const uint8_t *private_key,const uint8_t *peer,uint8_t *secret);
int s3_scalar_reduce(unsigned curve,const void *input,size_t size,uint8_t *scalar);
int s3_scalar_add(unsigned curve,const uint8_t *a,const uint8_t *b,uint8_t *scalar);
int s3_modmul(const void *a,const void *b,const void *modulus,size_t size,void *output);
int s3_point_add(unsigned curve,const uint8_t *a,const uint8_t *b,uint8_t *point);
int s3_digest(mbedtls_md_type_t type,const void *input,size_t size,uint8_t *output);
int s3_hmac(mbedtls_md_type_t type,const void *key,size_t key_size,const void *input,size_t size,uint8_t *output);
int s3_hkdf(mbedtls_md_type_t type,const void *salt,size_t salt_size,const void *input,size_t size,const void *info,size_t info_size,void *output,size_t output_size);
int s3_pbkdf2(mbedtls_md_type_t type,const void *pin,size_t pin_size,const void *salt,size_t salt_size,unsigned iterations,void *output,size_t output_size);
int s3_aes(unsigned mode,int encrypt,const uint8_t *key,unsigned bits,const uint8_t iv[16],const void *input,size_t size,void *output);
int s3_cmac(const uint8_t *key,unsigned bits,const void *input,size_t size,uint8_t output[16]);
int s3_gcm(int encrypt,const uint8_t *key,unsigned bits,const void *nonce,size_t nonce_size,const void *aad,size_t aad_size,const void *input,size_t size,void *output,uint8_t tag[16]);
int s3_des3(int encrypt,const uint8_t key[24],const uint8_t iv[8],const void *input,size_t size,void *output);
int s3_x25519_public(const uint8_t private_key[32],uint8_t public_key[32]);
int s3_x25519(const uint8_t private_key[32],const uint8_t peer[32],uint8_t secret[32]);
int s3_rsa_generate(mbedtls_rsa_context *key,unsigned bits);
int s3_rsa_import(mbedtls_rsa_context *key,const uint8_t *n,size_t nn,const uint8_t *e,size_t en,const uint8_t *p,size_t pn,const uint8_t *q,size_t qn,const uint8_t *d,size_t dn);
int s3_rsa_signature(mbedtls_rsa_context *key,int pss,mbedtls_md_type_t hash_type,const uint8_t *hash,size_t hash_size,uint8_t *signature);
int s3_rsa_check(mbedtls_rsa_context *key,int pss,mbedtls_md_type_t hash_type,const uint8_t *hash,size_t hash_size,const uint8_t *signature);
int s3_rsa_decipher(mbedtls_rsa_context *key,int oaep,mbedtls_md_type_t hash_type,const void *label,size_t label_size,const uint8_t *input,void *output,size_t capacity,size_t *size);
int s3_rsa_encipher(mbedtls_rsa_context *key,int oaep,mbedtls_md_type_t hash_type,const void *label,size_t label_size,const void *input,size_t size,uint8_t *output);
int s3_p384_seed(const uint8_t seed[32],uint8_t scalar[48]);
unsigned s3_der_signature(const uint8_t *signature,unsigned scalar_size,uint8_t *output);

int s3_rsa_encode_sha256(unsigned bits,int pss,const uint8_t hash[32],uint8_t *encoded);

int s3_rsa_raw(mbedtls_rsa_context *key,int private_operation,const uint8_t *input,uint8_t *output);
int s3_ed25519_verify(const uint8_t public_key[32],const void *message,size_t size,const uint8_t signature[64]);
