/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#define ESP_OK 0
#define HID_ITF_PROTOCOL_NONE 0
#define TUD_CONFIG_DESC_LEN 9
#define TUD_HID_INOUT_DESC_LEN 32
#define TUD_CONFIG_DESCRIPTOR(...) 0
#define TUD_HID_INOUT_DESCRIPTOR(...) 0
#define TUSB_DESC_STRING 3
#define TUSB_DESC_DEVICE 1
#define TUSB_DESC_ENDPOINT 5
#define CONTROL_STAGE_SETUP 1
#define TU_ATTR_ALIGNED(n) __attribute__((aligned(n)))
typedef enum { HID_REPORT_TYPE_INPUT=1,HID_REPORT_TYPE_OUTPUT=2 } hid_report_type_t;
typedef enum { XFER_RESULT_SUCCESS,XFER_RESULT_FAILED,XFER_RESULT_STALLED,XFER_RESULT_TIMEOUT,XFER_RESULT_INVALID } xfer_result_t;
typedef struct __attribute__((packed)) { uint8_t bLength,bDescriptorType;uint16_t bcdUSB;uint8_t bDeviceClass,bDeviceSubClass,bDeviceProtocol,bMaxPacketSize0;uint16_t idVendor,idProduct,bcdDevice;uint8_t iManufacturer,iProduct,iSerialNumber,bNumConfigurations; } tusb_desc_device_t;
typedef struct __attribute__((packed)) { uint8_t bLength,bDescriptorType,bInterfaceNumber,bAlternateSetting,bNumEndpoints,bInterfaceClass,bInterfaceSubClass,bInterfaceProtocol,iInterface; } tusb_desc_interface_t;
typedef struct __attribute__((packed)) { uint8_t bLength,bDescriptorType,bEndpointAddress,bmAttributes;uint16_t wMaxPacketSize;uint8_t bInterval; } tusb_desc_endpoint_t;
typedef struct __attribute__((packed)) { uint8_t bmRequestType,bRequest;uint16_t wValue,wIndex,wLength; } tusb_control_request_t;
bool tud_control_status(uint8_t,const tusb_control_request_t *);
bool tud_control_xfer(uint8_t,const tusb_control_request_t *,void *,unsigned);
bool tud_mounted(void);
bool tud_suspended(void);
bool tud_hid_ready(void);
bool tud_hid_report(uint8_t,const void *,uint16_t);
bool tud_task_ext(uint32_t,bool);
bool tusb_init(void);

bool tud_task_event_ready(void);
