/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "device_roots.h"
#include "mbedtls/rsa.h"
int s3_efuse_hmac(S3HmacKey key,const void *input,size_t size,uint8_t output[32]);
int s3_ds_sign(const S3DsKey *key,S3HmacKey key_id,const void *encoded_message,void *signature);

int s3_sha512_t(unsigned bits,const void *input,size_t size,uint8_t *output);
void platform_crypto_cleanup(void);

int s3_ds_sign_sha256(const S3DsKey *key,S3HmacKey id,mbedtls_rsa_context *public_key,int pss,const uint8_t hash[32],uint8_t *signature);
