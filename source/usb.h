/* SPDX-FileCopyrightText: Copyright (c) 2019 Ha Thach (tinyusb.org)
 * SPDX-License-Identifier: MIT
 * Modified for S3Key: local device API.
 */
#pragma once
#include "usb_common.h"
#include "usb_queue.h"
#include "usb_device.h"
#include "usb_hid.h"
bool tusb_init(void);
bool tusb_inited(void);
void tusb_int_handler(uint8_t rhport,bool in_isr);
bool tusb_deinit(uint8_t rhport);
