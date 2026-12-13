/* SPDX-FileCopyrightText: Copyright (c) 2019-2026 Ha Thach (tinyusb.org)
 * SPDX-License-Identifier: MIT
 * Modified for S3Key: fixed ESP32-S3 full-speed HID/CCID device.
 */
#pragma once
#include "usb_compiler.h"
#define CFG_TUD_CONFIGURE_DWC2_DEFAULT {.bm_double_buffered = 0, .vbus_sensing = 0}
#define CFG_TUD_ENDPOINT0_BUFSIZE 64
#define CFG_TUD_ENDPOINT0_SIZE 64
#define CFG_TUD_ENDPPOINT_MAX 7
#define CFG_TUD_HID 1
#define CFG_TUD_HID_EP_BUFSIZE 64
#define CFG_TUD_INTERFACE_MAX 2
#define CFG_TUD_LOG_LEVEL 2
#define CFG_TUD_MEM_SECTION
#define CFG_TUD_TASK_EVENTS_PER_RUN 1
#define CFG_TUSB_DEBUG 0
#define TUP_USBD_XFER_ISR 1
#define TU_ATTR_FAST_FUNC
#define TUD_VALIDATE_BASIC(condition) (condition)
#define TUD_EPBUF_DEF(name,size) __attribute__((aligned(4))) uint8_t name[size]
