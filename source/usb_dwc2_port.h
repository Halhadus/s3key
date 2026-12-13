/* Modified for S3Key: local ESP32-S3 implementation. */
/*
 * SPDX-FileCopyrightText: Copyright (c) 2021, Ha Thach (tinyusb.org)
 * SPDX-License-Identifier: MIT
 */
#ifndef TUSB_DWC2_ESP32_H_
#define TUSB_DWC2_ESP32_H_
#include "runtime.h"
#define DWC2_EP_MAX 7
static const dwc2_controller_t _dwc2_controller[]={{.reg_base=0x60080000,.irqnum=38,.ep_count=7,.ep_in_count=5,.otg_dfifo_depth=256}};
static unsigned irq_attached;
static void dwc2_interrupt(void *argument) { (void)argument;dcd_int_handler(0); }
TU_ATTR_ALWAYS_INLINE static inline void dwc2_int_set(uint8_t rhport,tusb_role_t role,bool enabled) { (void)rhport;(void)role;if(enabled && !irq_attached) { if(!s3_irq_attach(38,2,dwc2_interrupt,0)) s3_panic();irq_attached=1; }s3_irq_enable(2,enabled); }
TU_ATTR_ALWAYS_INLINE static inline void dwc2_remote_wakeup_delay(void) { s3_delay_us(1000); }
#endif
