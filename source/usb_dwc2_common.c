/* SPDX-FileCopyrightText: Copyright (c) 2024 Ha Thach (tinyusb.org)
 * SPDX-License-Identifier: MIT
 * Modified for S3Key: ESP32-S3 full-speed PIO controller initialization.
 */
#include "usb_dwc2_common.h"
#include "runtime.h"
void dwc2_wait(volatile uint32_t *reg,uint32_t mask,uint32_t value) {
    uint64_t deadline=s3_time_us()+10000;
    while((*reg&mask)!=value) if(s3_time_us()>=deadline) s3_panic();
}
static void reset_core(dwc2_regs_t *dwc2) {
    dwc2_wait(&dwc2->grstctl,GRSTCTL_AHBIDL,GRSTCTL_AHBIDL);
    uint32_t revision=dwc2->gsnpsid&DWC2_CORE_REV_MASK;dwc2->grstctl|=GRSTCTL_CSRST;
    if(revision<(DWC2_CORE_REV_4_20a&DWC2_CORE_REV_MASK)) dwc2_wait(&dwc2->grstctl,GRSTCTL_CSRST,0);
    else { dwc2_wait(&dwc2->grstctl,GRSTCTL_CSRST_DONE,GRSTCTL_CSRST_DONE);dwc2->grstctl=(dwc2->grstctl&~GRSTCTL_CSRST)|GRSTCTL_CSRST_DONE; }
    dwc2_wait(&dwc2->grstctl,GRSTCTL_AHBIDL,GRSTCTL_AHBIDL);
}
bool dwc2_core_init(dwc2_regs_t *dwc2) {
    if(!dwc2) return false;
    uint32_t id=dwc2->gsnpsid&TU_GENMASK(31,16);
    if(id!=DWC2_OTG_ID && id!=DWC2_FS_IOT_ID) return false;
    dwc2->gahbcfg&=~GAHBCFG_GINT;uint32_t config=dwc2->gusbcfg|GUSBCFG_PHYSEL;dwc2->gusbcfg=config;reset_core(dwc2);
    dwc2->gusbcfg=(config&~GUSBCFG_TRDT_Msk)|(5u<<GUSBCFG_TRDT_Pos)|(7u<<GUSBCFG_TOCAL_Pos);
    dwc2->pcgcctl&=~(PCGCCTL_STOPPCLK|PCGCCTL_GATEHCLK|PCGCCTL_PWRCLMP|PCGCCTL_RSTPDWNMODULE);
    dfifo_flush_tx(dwc2,0x10);dfifo_flush_rx(dwc2);dwc2->gintsts=UINT32_MAX;dwc2->gotgint=UINT32_MAX;dwc2->gintmsk=GINTSTS_RXFLVL;return true;
}
void dwc2_core_deinit(dwc2_regs_t *dwc2) {
    if(!dwc2) return;
    dwc2->gahbcfg&=~GAHBCFG_GINT;reset_core(dwc2);dwc2->pcgcctl|=PCGCCTL_STOPPCLK|PCGCCTL_GATEHCLK;
}
