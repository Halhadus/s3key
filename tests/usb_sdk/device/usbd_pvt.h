/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "tusb.h"
typedef struct { const char *name;void (*init)(void);bool (*deinit)(void);void (*reset)(uint8_t);uint16_t (*open)(uint8_t,const tusb_desc_interface_t *,uint16_t);bool (*control_xfer_cb)(uint8_t,uint8_t,const tusb_control_request_t *);bool (*xfer_cb)(uint8_t,uint8_t,xfer_result_t,uint32_t); } usbd_class_driver_t;
bool usbd_edpt_open(uint8_t port,const tusb_desc_endpoint_t *endpoint);
bool usbd_edpt_xfer(uint8_t port,uint8_t endpoint,uint8_t *data,unsigned size,bool is_isr);
bool usbd_edpt_claim(uint8_t port,uint8_t endpoint);
void usbd_edpt_release(uint8_t port,uint8_t endpoint);
