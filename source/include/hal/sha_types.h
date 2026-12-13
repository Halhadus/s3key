/* Modified for S3Key: local ESP32-S3 implementation. */
/*
 * SPDX-FileCopyrightText: 2020-2025 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "target_config.h"

/* Use enum from rom for backwards compatibility */
#include "rom/sha.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Use enum from rom for backwards compatibility */
typedef SHA_TYPE esp_sha_type;

#ifdef __cplusplus
}
#endif
