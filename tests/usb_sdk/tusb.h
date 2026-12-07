/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#define TU_ATTR_ALIGNED(n) __attribute__((aligned(n)))
#define CONTROL_STAGE_SETUP 0
#define TUSB_DESC_ENDPOINT 5
#define XFER_RESULT_SUCCESS 0
typedef unsigned xfer_result_t;
typedef struct { uint8_t bLength,bDescriptorType,bInterfaceNumber,bAlternateSetting,bNumEndpoints,bInterfaceClass; } tusb_desc_interface_t;
typedef struct { uint8_t bLength,bDescriptorType,bEndpointAddress,bmAttributes;uint16_t wMaxPacketSize;uint8_t bInterval; } tusb_desc_endpoint_t;
typedef struct { uint8_t bmRequestType,bRequest;uint16_t wValue,wIndex,wLength; } tusb_control_request_t;
bool tud_mounted(void);
bool tud_control_status(uint8_t port,const tusb_control_request_t *request);
bool tud_control_xfer(uint8_t port,const tusb_control_request_t *request,void *data,unsigned size);
