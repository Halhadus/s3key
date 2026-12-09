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
typedef enum { HID_REPORT_TYPE_INPUT=1,HID_REPORT_TYPE_OUTPUT=2 } hid_report_type_t;
typedef struct { uint8_t bLength,bDescriptorType;uint16_t bcdUSB;uint8_t bMaxPacketSize0;uint16_t idVendor,idProduct,bcdDevice;uint8_t iManufacturer,iProduct,bNumConfigurations; } tusb_desc_device_t;
bool tud_mounted(void);
bool tud_suspended(void);
bool tud_hid_ready(void);
bool tud_hid_report(uint8_t,const void *,uint16_t);
bool tud_task_ext(uint32_t,bool);
bool tusb_init(void);
