/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stddef.h>
#include <stdint.h>
typedef enum { S3_HMAC0,S3_HMAC1,S3_HMAC2,S3_HMAC3,S3_HMAC4,S3_HMAC5 } S3HmacKey;
typedef struct { uint32_t rsa_length;uint8_t iv[16],c[1584]; } S3DsKey;
int s3_root_hmac(S3HmacKey key,const void *input,size_t size,uint8_t output[32]);
int s3_root_sign(const void *message,const S3DsKey *key,S3HmacKey id,void *signature);
