/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "esp_ds.h"
#include "mbedtls/rsa.h"
#include "mbedtls/md.h"
int s3_hardware_hash(mbedtls_md_type_t type,const void *input,size_t size,uint8_t *output);
int s3_efuse_hmac(hmac_key_id_t key,const void *input,size_t size,uint8_t output[32]);
int s3_ds_sign(const esp_ds_data_t *key,hmac_key_id_t key_id,const void *encoded_message,void *signature);
int s3_rsa_sign(mbedtls_rsa_context *key,const uint8_t hash[32],uint8_t *signature);
int s3_rsa_decrypt(mbedtls_rsa_context *key,const uint8_t *input,void *output,size_t capacity,size_t *size);

int s3_sha512_t(unsigned bits,const void *input,size_t size,uint8_t *output);
void platform_crypto_cleanup(void);

int s3_ds_sign_sha256(const esp_ds_data_t *key,hmac_key_id_t id,mbedtls_rsa_context *public_key,int pss,const uint8_t hash[32],uint8_t *signature);
