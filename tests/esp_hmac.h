/* SPDX-License-Identifier: GPL-3.0-or-later. Native HMAC peripheral substitution. */
#pragma once
#include <stddef.h>
#include <stdint.h>
#define HMAC_KEY0 0
#define ESP_OK 0
int esp_hmac_calculate(unsigned key,const void *input,size_t size,uint8_t output[32]);
