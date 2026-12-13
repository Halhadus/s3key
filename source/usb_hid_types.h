/* SPDX-FileCopyrightText: Copyright (c) 2019 Ha Thach (tinyusb.org)
 * SPDX-License-Identifier: MIT
 * Modified for S3Key: HID/CCID device implementation.
 */
#pragma once
#include "usb_common.h"
typedef struct TU_ATTR_PACKED {
    uint8_t bLength,bDescriptorType;uint16_t bcdHID;uint8_t bCountryCode,bNumDescriptors,bReportType;uint16_t wReportLength;
} tusb_hid_descriptor_hid_t;
enum { HID_SUBCLASS_NONE=0,HID_SUBCLASS_BOOT=1 };
enum { HID_ITF_PROTOCOL_NONE=0 };
enum { HID_DESC_TYPE_HID=0x21,HID_DESC_TYPE_REPORT=0x22 };
enum { HID_PROTOCOL_BOOT=0,HID_PROTOCOL_REPORT=1 };
typedef enum { HID_REPORT_TYPE_INVALID=0,HID_REPORT_TYPE_INPUT,HID_REPORT_TYPE_OUTPUT,HID_REPORT_TYPE_FEATURE } hid_report_type_t;
enum { HID_REQ_CONTROL_GET_REPORT=1,HID_REQ_CONTROL_GET_IDLE=2,HID_REQ_CONTROL_GET_PROTOCOL=3,HID_REQ_CONTROL_SET_REPORT=9,HID_REQ_CONTROL_SET_IDLE=10,HID_REQ_CONTROL_SET_PROTOCOL=11 };
