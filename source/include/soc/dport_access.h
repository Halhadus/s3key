/* Modified for S3Key: local ESP32-S3 implementation. */
/*
 * SPDX-FileCopyrightText: 2010-2022 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// ESP32S3 does not have DPORT bus, so these macros are all same as the non-DPORT versions

/**
 * @brief Read a sequence of DPORT registers to the buffer.
 *
 * @param[out] buff_out  Contains the read data.
 * @param[in]  address   Initial address for reading registers.
 * @param[in]  num_words The number of words.
 */
void esp_dport_access_read_buffer(uint32_t *buff_out, uint32_t address, uint32_t num_words);

// _DPORT_REG_WRITE & DPORT_REG_WRITE are equivalent.
#define _DPORT_REG_READ(_r)        (*(volatile uint32_t *)(_r))

// Write value to DPORT register (does not require protecting)

#define DPORT_REG_READ(_r)    _DPORT_REG_READ(_r)

//get bit or get bits from register
#define DPORT_REG_GET_BIT(_r, _b)  (DPORT_REG_READ(_r) & (_b))

//set bit or set bits to register

//clear bit or clear bits of register

//set bits of register controlled by mask

//get field from register, uses field _S & _V to determine mask

//set field to register, used when _f is not left shifted by _f##_S

//get field value from a variable, used when _f is not left shifted by _f##_S

//get field value from a variable, used when _f is left shifted by _f##_S

//set field value to a variable, used when _f is not left shifted by _f##_S

//set field value to a variable, used when _f is left shifted by _f##_S

//generate a value from a field value, used when _f is not left shifted by _f##_S

//generate a value from a field value, used when _f is left shifted by _f##_S

//Register read macros with an underscore prefix access DPORT memory directly. In IDF apps, use the non-underscore versions to be SMP-safe.

//write value to register

//clear bits of register controlled by mask

//set bits of register controlled by mask

//get bits of register controlled by mask

//get bits of register controlled by highest bit and lowest bit

//set bits of register controlled by mask and shift

//get field of register
//}}

#ifdef __cplusplus
}
#endif
