/* SPDX-License-Identifier: GPL-3.0-or-later. USB CCID class driver. */
#include "authenticator.h"
#include "ccid.h"
#include <usb.h>
#include <usb_device_private.h>
static uint8_t bulk_out[64] TU_ATTR_ALIGNED(4),bulk_in[CCID_MAX_MSG+80] TU_ATTR_ALIGNED(4);
static unsigned opened;
static void init(void) { opened=0; }
static bool deinit(void) { opened=0;wipe(bulk_out,sizeof(bulk_out));wipe(bulk_in,sizeof(bulk_in));return true; }
static void reset(uint8_t port) { (void)port;opened=0;wipe(bulk_out,sizeof(bulk_out));wipe(bulk_in,sizeof(bulk_in));ccid_reset(); }
static uint16_t open(uint8_t port,const tusb_desc_interface_t *itf,uint16_t size) { if(itf->bInterfaceClass!=0x0b || itf->bNumEndpoints!=2 || size<77) return 0;const uint8_t *p=(const uint8_t *)itf+9;if(p[0]!=54 || p[1]!=0x21) return 0;p+=54;for(unsigned i=0;i<2;i++,p+=7) if(p[0]!=7 || p[1]!=TUSB_DESC_ENDPOINT || !usbd_edpt_open(port,(const tusb_desc_endpoint_t *)p)) return 0;if(!usbd_edpt_xfer(port,0x02,bulk_out,64,false)) return 0;opened=1;return 77; }
static bool control(uint8_t port,uint8_t stage,const tusb_control_request_t *r) { static const uint32_t clock=4000,rate=9600;if(r->wIndex!=1) return false;if(stage!=CONTROL_STAGE_SETUP) return true;if(r->bmRequestType==0x21 && r->bRequest==1 && !r->wLength) { ccid_abort(r->wValue&255,r->wValue>>8);return tud_control_status(port,r); }if(r->bmRequestType!=0xa1 || r->wValue) return false;if(r->bRequest==2) return tud_control_xfer(port,r,(void *)&clock,sizeof(clock));if(r->bRequest==3) return tud_control_xfer(port,r,(void *)&rate,sizeof(rate));return false; }
static bool transfer(uint8_t port,uint8_t ep,xfer_result_t result,uint32_t n) { if(ep==0x02) { if(result==XFER_RESULT_SUCCESS && n<=sizeof(bulk_out)) ccid_receive(bulk_out,n);wipe(bulk_out,sizeof(bulk_out));return usbd_edpt_xfer(port,ep,bulk_out,64,false); }if(ep==0x82) { wipe(bulk_in,sizeof(bulk_in));return true; }return false; }
usbd_class_driver_t const *usbd_app_driver_get_cb(uint8_t *count) { static const usbd_class_driver_t driver={.name="S3Key CCID",.init=init,.deinit=deinit,.reset=reset,.open=open,.control_xfer_cb=control,.xfer_cb=transfer};*count=1;return &driver; }
int ccid_send(const uint8_t *p,unsigned n) { if(!opened || !tud_mounted() || n>sizeof(bulk_in) || !usbd_edpt_claim(0,0x82)) return 0;memcpy(bulk_in,p,n);if(usbd_edpt_xfer(0,0x82,bulk_in,n,false)) return 1;wipe(bulk_in,sizeof(bulk_in));usbd_edpt_release(0,0x82);return 0; }
