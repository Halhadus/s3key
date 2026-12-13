/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "authenticator.h"
#include "led.h"
#include "transport.h"
#include "smartcard.h"
#include "ccid.h"
#include "power.h"
#include "image.h"
int platform_init(void);
void update_tick(void);
unsigned update_next_ms(void);
int crypto_extended_selftest(void);
static int selftest(void) { static const uint8_t expected[32]={0xba,0x78,0x16,0xbf,0x8f,0x01,0xcf,0xea,0x41,0x41,0x40,0xde,0x5d,0xae,0x22,0x23,0xb0,0x03,0x61,0xa3,0x96,0x17,0x7a,0x9c,0xb4,0x10,0xff,0x61,0xf2,0x00,0x15,0xad};uint8_t h[32],d[32],q[64],sig[64];hash256("abc",3,h);int ok=equal(h,expected,32) && crypto_extended_selftest() && ed_selftest() && p256_generate(d,q) && p256_sign(d,h,sig) && p256_verify(q,h,sig);wipe(d,32);wipe(q,64);wipe(sig,64);wipe(h,32);return ok; }
void app_main(void) {
    const ImageSlot *running=image_running();unsigned boot_state;int image_ok=running && image_state(running,&boot_state)==0,pending=image_ok && boot_state==IMAGE_PENDING;
    boot_status=1;if(!image_ok) { recovery_mode=1;boot_status=7; }if(!power_init()) { recovery_mode=1;boot_status=9; }if(!platform_init()) { recovery_mode=1;boot_status=2; }power_poll();power_active(1);
    if(!crypto_init() || !selftest()) { recovery_mode=1;boot_status=3; }
    if(!recovery_mode && !(pending?storage_probe():storage_load())) { recovery_mode=1;boot_status=6; }
    if(!recovery_mode && !objects_probe()) { recovery_mode=1;boot_status=8; }
    platform_crypto_cleanup();power_active(0);usb_app_init();application_ready=!pending;uint32_t started=ticks(),mounted_at=0;unsigned mounted_before=0;
    for(;;) { usb_app_poll();ctap_poll(ticks());update_tick();led_poll();int mounted=transport_mounted();if(mounted && !mounted_before) mounted_at=ticks();mounted_before=mounted;if(pending && recovery_mode) { if(image_rollback()!=0) pending=0; }
        else if(pending && mounted && (uint32_t)(ticks()-mounted_at)>=2000) { if(image_confirm()!=0) { recovery_mode=1;boot_status=7; }else if(!storage_load()) { recovery_mode=1;boot_status=6; }else boot_status=0;platform_crypto_cleanup();pending=0;application_ready=1; }
        else if(pending && (uint32_t)(ticks()-started)>=30000) { if(image_rollback()!=0) { recovery_mode=1;boot_status=7;pending=0; } }
        else if(!pending && !recovery_mode) boot_status=0;
        unsigned wait=power_next_ms(),next=led_next_ms();if(next<wait) wait=next;next=transport_next_ms();if(next<wait) wait=next;next=ccid_next_ms();if(next<wait) wait=next;next=update_next_ms();if(next<wait) wait=next;
        if(pending) { next=deadline_ms(ticks(),started,30000);if(next<wait) wait=next;if(mounted) { next=deadline_ms(ticks(),mounted_at,2000);if(next<wait) wait=next; } }transport_wait(wait);
    }
}
