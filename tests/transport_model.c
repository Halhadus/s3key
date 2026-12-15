/* SPDX-License-Identifier: GPL-3.0-or-later. CTAPHID test peer, no USB hardware. */
#include "authenticator.h"
#include "transport.h"
static uint32_t now;
static unsigned storage_loads,channel_switches;
static uint8_t packets[256][64];
static unsigned count,inject_cancel,keepalive_failures,slow_response,cleaning,cleanup_services,cleanup_owner;
static uint32_t sent_at[256];
static void capture_power(void);
int storage_ok=1,crypto_fault,recovery_mode,application_ready=1;
unsigned boot_status;
uint32_t ticks(void) { return now; }
void model_advance(unsigned ms) { now+=ms; }
void model_clear(void) { count=keepalive_failures=slow_response=cleanup_services=cleanup_owner=0; }
void model_keepalive_failures(unsigned n) { keepalive_failures=n; }
void model_slow_response(unsigned value) { slow_response=value; }
unsigned model_packet_time(unsigned index) { return index<count?sent_at[index]:0; }
unsigned model_count(void) { return count; }
void model_packet(unsigned i,void *out) { if(i<count) memcpy(out,packets[i],64); }
void model_cancel(unsigned value) { inject_cancel=value; }
int hid_send(const uint8_t b[64]) { if(b[4]==0xbb && keepalive_failures) { keepalive_failures--;return 0; }if(b[4]==0x90 && slow_response) { unsigned delay=slow_response;slow_response=0;for(unsigned i=0;i<delay;i++) platform_poll();return 0; }if(count==256) return 0;sent_at[count]=now;memcpy(packets[count++],b,64);return 1; }
int transport_mounted(void) { return 1; }
void transport_service(void) { if(cleaning) cleanup_services++;if(inject_cancel) { uint8_t b[64]={0};putbe32(b,inject_cancel);b[4]=0x91;inject_cancel=0;hid_receive(b); }now++; }
void transport_wait(unsigned ms) { now+=ms;transport_service(); }
void vault_reset(void) {}
void vault_channel_reset(uint32_t channel) { (void)channel; }
void vault_poll(void) {}
unsigned vault_next_ms(void) { return UINT32_MAX; }
unsigned vault_request(uint32_t channel,const uint8_t *p,unsigned n,uint8_t *out) { capture_power();(void)channel;if(n && p[0]==0xfe) for(unsigned i=0;i<200;i++) platform_poll();out[0]=0x90;out[1]=0;memcpy(out+2,p,n);return n+2; }
void ctap_reset_session(void) {}
void ctap_channel(unsigned cid) { (void)cid;channel_switches++; }
unsigned model_channel_switches(void) { return channel_switches; }
int storage_reload(void) { storage_loads++;return 1; }
unsigned model_storage_loads(void) { return storage_loads; }
void model_application_ready(int ready) { application_ready=ready; }
void model_starting(int value) { application_ready=!value;boot_status=value?1:0; }
int user_presence(unsigned timeout) { (void)timeout;platform_poll();return !operation_cancelled(); }
unsigned ctap_request(const uint8_t *p,unsigned n,uint8_t *out) { capture_power();if(n && p[0]==0xfd) { presence_status(1);for(unsigned i=0;i<20;i++) transport_progress();presence_status(0);for(unsigned i=0;i<250;i++) transport_progress();out[0]=0;return 1; }if(n && p[0]==0xfc) { presence_status(1);transport_progress();presence_status(0);out[0]=0;return 1; }if(n && p[0]==0xfe) { for(unsigned i=0;i<200;i++) platform_poll();out[0]=operation_cancelled()?0x2d:0;return 1; }out[0]=0;memcpy(out+1,p,n);return n+1; }
unsigned u2f_request(const uint8_t *p,unsigned n,uint8_t *out) { capture_power(); memcpy(out,p,n);return n; }
unsigned update_request(const uint8_t *p,unsigned n,uint8_t *out) { capture_power(); (void)p;(void)n;out[0]=0;return 1; }

void ccid_keepalive(void) {}
void ccid_poll(void) {}
static unsigned wink_count;
void led_wink(void) { wink_count++; }
unsigned model_winks(void) { return wink_count; }
unsigned model_cleanup_services(void) { return cleanup_services; }
unsigned model_cleanup_owner(void) { return cleanup_owner; }

#ifndef HOST_TEST
static unsigned power_working,command_power;
void power_active(int value) { power_working=!!value; }
int power_is_active(void) { return power_working; }
void power_poll(void) {}
void platform_crypto_cleanup(void) { cleanup_owner=usb_is_executing();cleaning=1;transport_progress();cleaning=0; }
void led_presence(int waiting) { (void)waiting; }
unsigned model_command_power(void) { return command_power; }
static void capture_power(void) { command_power=power_working; }
#else
static void capture_power(void) {}
#endif
