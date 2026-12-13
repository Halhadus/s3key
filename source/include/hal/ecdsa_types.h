/* Modified for S3Key: local ESP32-S3 implementation. */
/*
 * SPDX-FileCopyrightText: 2023-2025 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#include "soc/soc_caps.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief ECDSA peripheral work modes
 */
typedef enum {
    ECDSA_MODE_SIGN_VERIFY,
    ECDSA_MODE_SIGN_GEN,
    ECDSA_MODE_EXPORT_PUBKEY,
} ecdsa_mode_t;

/**
 * @brief ECDSA curve options
 */
typedef enum {
    ECDSA_CURVE_SECP192R1,
    ECDSA_CURVE_SECP256R1,
    ECDSA_CURVE_SECP384R1,
    ECDSA_CURVE_SM2,
} ecdsa_curve_t;

/**
 * @brief Source of SHA message that is to be signed/verified
 */
typedef enum {
    ECDSA_Z_USE_SHA_PERI,
    ECDSA_Z_USER_PROVIDED,
} ecdsa_sha_mode_t;

/**
 * @brief ECDSA signature type
 */
typedef enum {
    ECDSA_K_TYPE_TRNG,
} ecdsa_sign_type_t;

/**
 * @brief Macro to combine two key blocks into a single integer
 * @note Least significant 4 bits stores block number of the low key block, and the next 4 bits store the high key block number.
 */

/**
 * @brief Macro to extract high and low key block numbers from a combined integer
 * @note Extracts high block from bits 4-7 and low block from bits 0-3
 */

#ifdef __cplusplus
}
#endif
