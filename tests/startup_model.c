/* SPDX-License-Identifier: GPL-3.0-or-later. Startup API fault model for main.c. */
#include "authenticator.h"
#include "image.h"
#include <setjmp.h>
static jmp_buf stop;
static unsigned phase,now,pending,confirmed_at,counts[9];
static const ImageSlot partition={APP_BASE,APP_SIZE};
int recovery_mode,application_ready,crypto_fault,storage_ok,usb_configured;
unsigned boot_status;
void app_main(void);
unsigned model_start(unsigned failure,unsigned candidate) { phase=failure;pending=candidate;now=confirmed_at=recovery_mode=application_ready=crypto_fault=usb_configured=0;storage_ok=1;memset(counts,0,sizeof(counts));if(!setjmp(stop)) app_main();return boot_status; }
unsigned startup_count(unsigned i) { return i<9?counts[i]:0; }
unsigned startup_confirmed_at(void) { return confirmed_at; }
uint32_t ticks(void) { return now; }
static void advance_time(unsigned ticks) { now+=ticks;if(now>40000) longjmp(stop,1); }
int platform_init(void) { return phase!=1; }
int crypto_init(void) { return phase!=2; }
void hash256(const void *p,unsigned n,uint8_t *out) { static const uint8_t h[]={0xba,0x78,0x16,0xbf,0x8f,0x01,0xcf,0xea,0x41,0x41,0x40,0xde,0x5d,0xae,0x22,0x23,0xb0,0x03,0x61,0xa3,0x96,0x17,0x7a,0x9c,0xb4,0x10,0xff,0x61,0xf2,0x00,0x15,0xad};(void)p;(void)n;memcpy(out,h,32); }
int crypto_extended_selftest(void) { return 1; }
int ed_selftest(void) { return 1; }
int p256_generate(uint8_t *d,uint8_t *q) { memset(d,1,32);memset(q,2,64);return 1; }
int p256_sign(const uint8_t *d,const uint8_t *h,uint8_t *s) { (void)d;(void)h;memset(s,3,64);return 1; }
int p256_verify(const uint8_t *q,const uint8_t *h,const uint8_t *s) { (void)q;(void)h;(void)s;return 1; }
int storage_load(void) { counts[4]++;return phase!=7 && phase!=9; }
int storage_probe(void) { return phase!=7; }
int objects_probe(void) { counts[5]++;return phase!=8; }
void platform_crypto_cleanup(void) {}
void usb_app_init(void) { counts[0]++;if(phase==3) { recovery_mode=1;boot_status=4; } }
void usb_app_poll(void) { if(!counts[1]) { counts[7]=boot_status;counts[8]=application_ready; }counts[1]++; }
void ctap_poll(uint32_t at) { (void)at;counts[6]++; }
void update_tick(void) {}
unsigned update_next_ms(void) { return UINT32_MAX; }
unsigned transport_next_ms(void) { return UINT32_MAX; }
unsigned ccid_next_ms(void) { return UINT32_MAX; }
unsigned led_next_ms(void) { return UINT32_MAX; }
int power_init(void) { return phase!=10; }
void power_poll(void) {}
void power_active(int active) { (void)active; }
unsigned power_next_ms(void) { return 5000; }
void transport_wait(unsigned timeout) { advance_time(timeout?timeout:1); }
void led_poll(void) {}
int transport_mounted(void) { if(phase==12) return now>=10000;if(phase==13) return now<1000 || now>=10000;if(phase==14) return now>=29000;return phase!=4; }
const ImageSlot *image_running(void) { return &partition; }
int image_state(const ImageSlot *p,unsigned *state) { (void)p;*state=pending?IMAGE_PENDING:IMAGE_VALID;return phase==11?-1:0; }
int image_confirm(void) { confirmed_at=now;counts[2]++;if(!counts[0] || counts[4] || !counts[5] || application_ready || now<2000) return -1;return phase==5?-1:0; }
int image_rollback(void) { counts[3]++;if(phase==6) return -1;longjmp(stop,1);return 0; }
