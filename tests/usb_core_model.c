/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "usb.h"
#include "usb_dcd.h"
#include "runtime.h"
#include "transport.h"
#include "ccid.h"
#include <string.h>
#include "../source/usb_app.c"
static struct { uint8_t *buffer;unsigned size,active,stalled; } endpoint[256];
static uint8_t received[64];
static unsigned received_size,received_class,power_suspended,resets,address,opened;
static uint64_t model_time;
static unsigned reject_endpoint=256;
int usb_configured,recovery_mode;
unsigned boot_status;
bool dcd_init(uint8_t port,const tusb_rhport_init_t *init) { return !port && init->role==TUSB_ROLE_DEVICE && init->speed==TUSB_SPEED_FULL; }
bool dcd_deinit(uint8_t port) { (void)port;return true; }
void dcd_int_handler(uint8_t port) { (void)port; }
void dcd_int_enable(uint8_t port) { (void)port; }
void dcd_int_disable(uint8_t port) { (void)port; }
void dcd_set_address(uint8_t port,uint8_t value) { address=value;dcd_edpt_xfer(port,0x80,0,0,false); }
void dcd_remote_wakeup(uint8_t port) { (void)port; }
void dcd_connect(uint8_t port) { (void)port; }
void dcd_disconnect(uint8_t port) { (void)port; }
void dcd_sof_enable(uint8_t port,bool value) { (void)port;(void)value; }
bool dcd_edpt_open(uint8_t port,const tusb_desc_endpoint_t *desc) { (void)port;opened|=1u<<(desc->bEndpointAddress&15);return true; }
void dcd_edpt_close_all(uint8_t port) { (void)port;memset(endpoint,0,sizeof(endpoint));opened=0; }
bool dcd_edpt_xfer(uint8_t port,uint8_t ep,uint8_t *buffer,uint16_t size,bool is_isr) { (void)port;(void)is_isr;if(reject_endpoint==ep) { reject_endpoint=256;return false; }endpoint[ep].buffer=buffer;endpoint[ep].size=size;endpoint[ep].active=1;return true; }
void dcd_edpt_stall(uint8_t port,uint8_t ep) { (void)port;endpoint[ep].stalled=1;endpoint[ep].active=0; }
void dcd_edpt_clear_stall(uint8_t port,uint8_t ep) { (void)port;endpoint[ep].stalled=0; }
int s3_usb_phy_init(void) { return 1; }
uint64_t s3_time_us(void) { return model_time; }
void s3_wait(uint32_t ms) { model_time+=(uint64_t)ms*1000; }
void s3_watchdog_feed(void) {}
static unsigned work_active;
void power_active(int active) { work_active=!!active; }
int power_is_active(void) { return work_active; }
void power_usb_suspend(int suspended) { power_suspended=!!suspended; }
void led_wink(void) {}
void hid_reset(void) { resets++; }
void ccid_reset(void) { resets++; }
void hid_receive(const uint8_t packet[64]) { memcpy(received,packet,64);received_size=64;received_class=1; }
void ccid_receive(const uint8_t *data,unsigned size) { if(size<=sizeof(received)) { memcpy(received,data,size);received_size=size;received_class=2; } }
void ccid_abort(unsigned slot,unsigned sequence) { (void)slot;(void)sequence; }
static void service(void) { while(tud_task_event_ready()) tud_task_ext(0,false); }
void model_core_init(void) { if(tusb_inited()) tusb_deinit(0);memset(endpoint,0,sizeof(endpoint));memset(received,0,sizeof(received));received_size=received_class=power_suspended=resets=address=opened=usb_started=usb_configured=recovery_mode=boot_status=0;reject_endpoint=256;model_time=123456000;usb_app_init();dcd_event_bus_reset(0,TUSB_SPEED_FULL,false);service(); }
void model_core_setup(const uint8_t request[8]) { endpoint[0].active=endpoint[0x80].active=endpoint[0].stalled=endpoint[0x80].stalled=0;dcd_event_setup_received(0,request,false);service(); }
unsigned model_core_pending(unsigned ep) { return ep<256 && endpoint[ep].active?endpoint[ep].size+1:0; }
unsigned model_core_read(unsigned ep,uint8_t *out) { if(ep>=256 || !endpoint[ep].active) return 0;unsigned size=endpoint[ep].size;if(size) memcpy(out,endpoint[ep].buffer,size);return size; }
int model_core_complete(unsigned ep,const uint8_t *data,unsigned size) { if(ep>=256 || !endpoint[ep].active || size>endpoint[ep].size) return 0;if(!(ep&128) && size) memcpy(endpoint[ep].buffer,data,size);endpoint[ep].active=0;dcd_event_xfer_complete(0,ep,size,XFER_RESULT_SUCCESS,false);service();return 1; }
unsigned model_core_received(uint8_t *out) { memcpy(out,received,received_size);return received_size; }
unsigned model_core_state(unsigned i) { unsigned values[]={usb_configured,power_suspended,resets,address,opened,received_class,recovery_mode,boot_status};return i<8?values[i]:0; }
void model_core_signal(unsigned event) { dcd_event_bus_signal(0,event,false);service(); }
void model_core_reject(unsigned ep) { reject_endpoint=ep; }
unsigned model_core_stalled(unsigned ep) { return ep<256 && endpoint[ep].stalled; }
int model_core_fail(unsigned ep) { if(ep>=256 || !endpoint[ep].active) return 0;endpoint[ep].active=0;dcd_event_xfer_complete(0,ep,0,XFER_RESULT_FAILED,false);service();return 1; }
