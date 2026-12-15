/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "authenticator.h"
#include "ccid.h"
static uint32_t now;
static unsigned count,busy,cancelled,inject,keepalive_failures,channel_switches;
static uint8_t packets[64][MAX_MSG+80];
static unsigned lengths[64];
static uint32_t packet_times[64];
void model_keepalive_failures(unsigned n) { keepalive_failures=n; }
unsigned model_packet_time(unsigned i) { return i<count?packet_times[i]:0; }
int usb_configured=1,crypto_fault,application_ready=1,recovery_mode;
unsigned boot_status;
void model_starting(int value) { application_ready=!value;boot_status=value?1:0; }
uint32_t ticks(void) { return now; }
void model_advance(unsigned n) { now+=n; }
void model_busy(unsigned n) { busy=n; }
void model_abort(unsigned seq) { inject=seq+1; }
unsigned model_count(void) { return count; }
unsigned model_packet(unsigned i,uint8_t *out) { if(i>=count) return 0;memcpy(out,packets[i],lengths[i]);return lengths[i]; }
void model_clear(void) { count=busy=cancelled=inject=keepalive_failures=channel_switches=0; }
void platform_poll(void) { now++;if(inject) { ccid_abort(0,inject-1);inject=0; }ccid_keepalive(); }
void transport_wait(unsigned ms) { now+=ms; }
int ccid_send(const uint8_t *p,unsigned n) { if(n==10 && (p[7]&0x80) && keepalive_failures) { keepalive_failures--;return 0; }if(count>=64) return 0;packet_times[count]=now;memcpy(packets[count],p,n);lengths[count++]=n;return 1; }
unsigned model_channel_switches(void) { return channel_switches; }
int transport_external_begin(int switch_channel) { cancelled=0;if(!busy && switch_channel) channel_switches++;return !busy; }
void transport_external_end(void) {}
void transport_external_cancel(void) { cancelled=1; }
void session_reset(void) {}
unsigned u2f_request(const uint8_t *p,unsigned n,uint8_t *out) { (void)p;(void)n;out[0]=0x90;out[1]=0;return 2; }
unsigned ctap_request(const uint8_t *p,unsigned n,uint8_t *out) { if(p[0]==0xfe) { for(unsigned i=0;i<200;i++) platform_poll();out[0]=cancelled?0x2d:0;return 1; }if(n>MAX_MSG) return 0;memcpy(out,p,n);return n; }

void smartcard_reset(void) {}
unsigned smartcard_request(const uint8_t *in,unsigned n,uint8_t *out) { (void)in;(void)n;out[0]=0x6a;out[1]=0x82;return 2; }
