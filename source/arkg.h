/* SPDX-License-Identifier: GPL-3.0-or-later. ARKG-P256 draft-08/10 wire profile. */
#pragma once
#include <stdint.h>
#include <stddef.h>
#define S3_PREVIEW_ALGORITHM (-65539)
int arkg_seed(const uint8_t entropy[64],uint8_t private_seed[64],uint8_t public_seed[128]);
int arkg_private(const uint8_t private_seed[64],const uint8_t handle[81],const uint8_t *context,unsigned context_size,uint8_t scalar[32]);
int arkg_public(const uint8_t public_seed[128],const uint8_t entropy[32],const uint8_t *context,unsigned context_size,uint8_t public_key[64],uint8_t handle[81]);
int s3_scalar_reduce(unsigned curve,const void *input,size_t size,uint8_t *scalar);
int s3_scalar_add(unsigned curve,const uint8_t *a,const uint8_t *b,uint8_t *scalar);
int s3_point_add(unsigned curve,const uint8_t *a,const uint8_t *b,uint8_t *point);
