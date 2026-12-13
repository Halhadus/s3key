/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "runtime.h"
#include "mmio.h"
#include "soc/system_struct.h"
#include "soc/usb_wrap_struct.h"
#include "soc/rtc_cntl_struct.h"
int s3_usb_phy_init(void) { uint32_t state=s3_irq_save();SYSTEM.perip_clk_en0.usb_clk_en=1;SYSTEM.perip_rst_en0.usb_rst=1;SYSTEM.perip_rst_en0.usb_rst=0;RTCCNTL.usb_conf.sw_hw_usb_phy_sel=1;RTCCNTL.usb_conf.sw_usb_phy_sel=1;USB_WRAP.otg_conf.phy_sel=0;USB_WRAP.otg_conf.pad_enable=1;s3_change(S3_IOMUX+4+4*19,3u<<10,3u<<10);s3_change(S3_IOMUX+4+4*20,3u<<10,3u<<10);USB_WRAP.otg_conf.exchg_pins_override=0;USB_WRAP.otg_conf.exchg_pins=0;USB_WRAP.otg_conf.pad_pull_override=0;USB_WRAP.otg_conf.pullup_value=1;USB_WRAP.otg_conf.srp_sessend_override=1;USB_WRAP.otg_conf.srp_sessend_value=0;s3_write(S3_GPIO+0x154+4*58,0x80|0x38);s3_write(S3_GPIO+0x154+4*59,0x80|0x3c);s3_write(S3_GPIO+0x154+4*60,0x80|0x38);s3_write(S3_GPIO+0x154+4*61,0x80|0x38);s3_irq_restore(state);s3_delay_us(100);return 1; }
