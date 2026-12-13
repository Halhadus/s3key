/* SPDX-FileCopyrightText: Copyright (c) 2019 Ha Thach (tinyusb.org)
 * SPDX-License-Identifier: MIT
 * Modified for S3Key: HID/CCID device implementation.
 */
#pragma once
#define TUSB_USBD_H_
#include "usb_common.h"
enum { TUD_CFGID_INVALID=0,TUD_CFGID_DWC2=100 };
typedef struct { uint16_t bm_double_buffered;bool vbus_sensing; } tud_configure_dwc2_t;
typedef union { tud_configure_dwc2_t dwc2; } tud_configure_param_t;
bool tud_configure(uint8_t rhport, uint32_t cfg_id, const void* cfg_param);
bool tud_rhport_init(uint8_t rhport, const tusb_rhport_init_t* rh_init);
bool tud_deinit(uint8_t rhport);
bool tud_inited(void);
bool tud_task_ext(uint32_t timeout_ms, bool in_isr);
bool tud_task_stop(void);
bool tud_task_event_ready(void);
tusb_speed_t tud_speed_get(void);
bool tud_connected(void);
bool tud_mounted(void);
bool tud_suspended(void);
bool tud_remote_wakeup(void);
bool tud_disconnect(void);
bool tud_connect(void);
void tud_sof_cb_enable(bool en);
bool tud_control_xfer(uint8_t rhport, tusb_control_request_t const * request, void* buffer, uint16_t len);
bool tud_control_status(uint8_t rhport, tusb_control_request_t const * request);
uint8_t const * tud_descriptor_device_cb(void);
uint8_t const * tud_descriptor_configuration_cb(uint8_t index);
uint16_t const* tud_descriptor_string_cb(uint8_t index, uint16_t langid);
uint8_t const * tud_descriptor_bos_cb(void);
uint8_t const* tud_descriptor_device_qualifier_cb(void);
uint8_t const* tud_descriptor_other_speed_configuration_cb(uint8_t index);
void tud_address_cb(uint8_t address);
void tud_mount_cb(void);
void tud_umount_cb(void);
void tud_suspend_cb(bool remote_wakeup_en);
void tud_resume_cb(void);
void tud_event_hook_cb(uint8_t rhport, uint32_t eventid, bool in_isr);
void tud_sof_cb(uint32_t frame_count);
bool tud_vendor_control_xfer_cb(uint8_t rhport, uint8_t stage, tusb_control_request_t const * request);
TU_ATTR_ALWAYS_INLINE static inline bool tud_ready(void) { return tud_mounted() && !tud_suspended(); }
#define TUD_CONFIG_DESC_LEN   (9)
#define TUD_CONFIG_DESCRIPTOR(config_num, _itfcount, _stridx, _total_len, _attribute, _power_ma) \
  9, TUSB_DESC_CONFIGURATION, U16_TO_U8S_LE(_total_len), _itfcount, config_num, _stridx, TU_BIT(7) | _attribute, (uint8_t)TU_MIN((_power_ma)/2, UINT8_MAX)
#define TUD_HID_INOUT_DESC_LEN    (9 + 9 + 7 + 7)
#define TUD_HID_INOUT_DESCRIPTOR(_itfnum, _stridx, _boot_protocol, _report_desc_len, _epout, _epin, _epsize, _ep_interval) \
  /* Interface */\
  9, TUSB_DESC_INTERFACE, _itfnum, 0, 2, TUSB_CLASS_HID, (uint8_t)((_boot_protocol != HID_ITF_PROTOCOL_NONE) ? (uint8_t)HID_SUBCLASS_BOOT : 0u), _boot_protocol, _stridx,\
  /* HID descriptor */\
  9, HID_DESC_TYPE_HID, U16_TO_U8S_LE(0x0111), 0, 1, HID_DESC_TYPE_REPORT, U16_TO_U8S_LE(_report_desc_len),\
  /* Endpoint Out */\
  7, TUSB_DESC_ENDPOINT, _epout, TUSB_XFER_INTERRUPT, U16_TO_U8S_LE(_epsize), _ep_interval, \
  /* Endpoint In */\
  7, TUSB_DESC_ENDPOINT, _epin, TUSB_XFER_INTERRUPT, U16_TO_U8S_LE(_epsize), _ep_interval
void dcd_int_handler(uint8_t rhport);
