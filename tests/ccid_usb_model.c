/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../source/ccid_usb.c"
static uint8_t accepted[64];
static unsigned accepted_size,busy,write_failure;
bool tud_mounted(void) { return true; }
bool tud_control_status(uint8_t p,const tusb_control_request_t *r) { (void)p;(void)r;return true; }
bool tud_control_xfer(uint8_t p,const tusb_control_request_t *r,void *d,unsigned n) { (void)p;(void)r;(void)d;(void)n;return true; }
bool usbd_edpt_open(uint8_t p,const tusb_desc_endpoint_t *e) { (void)p;(void)e;return true; }
bool usbd_edpt_xfer(uint8_t p,uint8_t e,uint8_t *d,unsigned n,bool is_isr) { (void)p;(void)e;(void)d;(void)n;(void)is_isr;return !write_failure; }
bool usbd_edpt_claim(uint8_t p,uint8_t e) { (void)p;(void)e;if(busy) return false;busy=1;return true; }
void usbd_edpt_release(uint8_t p,uint8_t e) { (void)p;(void)e;busy=0; }
void ccid_receive(const uint8_t *p,unsigned n) { memcpy(accepted,p,n);accepted_size=n; }
void ccid_reset(void) {}
void ccid_abort(unsigned slot,unsigned sequence) { (void)slot;(void)sequence; }
void model_usb_open(void) { opened=1;busy=write_failure=accepted_size=0; }
void model_usb_complete(void) { transfer(0,0x82,XFER_RESULT_SUCCESS,0);busy=0; }
void model_usb_reset(void) { reset(0);busy=0; }
unsigned model_usb_buffer(uint8_t *out) { memcpy(out,bulk_in,sizeof(bulk_in));return sizeof(bulk_in); }
unsigned model_usb_receive(const uint8_t *p,unsigned n,uint8_t *out) { memcpy(bulk_out,p,n);transfer(0,0x02,XFER_RESULT_SUCCESS,n);memcpy(out,accepted,accepted_size);for(unsigned i=0;i<64;i++) if(bulk_out[i]) return 0;return accepted_size; }

void model_usb_write_failure(void) { write_failure=1; }
unsigned model_usb_configure(unsigned failure) { uint8_t descriptor[77]={9,4,1,0,2,0x0b};descriptor[9]=54;descriptor[10]=0x21;descriptor[63]=descriptor[70]=7;descriptor[64]=descriptor[71]=TUSB_DESC_ENDPOINT;descriptor[65]=2;descriptor[72]=0x82;init();busy=0;write_failure=failure;return open(0,(const tusb_desc_interface_t *)descriptor,sizeof(descriptor)); }
