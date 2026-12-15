/* SPDX-License-Identifier: GPL-3.0-or-later. USB-independent CTAPHID framing. */
#include "authenticator.h"
#include "led.h"
#include "transport.h"
#include "ccid.h"
#include "power.h"
#include "vault.h"
int usb_configured;
static uint8_t rx[MAX_MSG],response[MAX_MSG+80];
static unsigned first_channel=1,last_channel,active,command,total,used,sequence,executing,cancelled,committed,pending,resync,reset_deferred;
static uint8_t nonce[8];
static uint32_t at,keepalive_at;
static unsigned waiting,keepalive_status,response_started;
static int startup_deferred(void) { return application_starting() && (command==0x83 || command==0xc1 || (command==0x90 && (total!=1 || rx[0]!=4)) || (command==0xc0 && (total!=1 || rx[0]))); }
static int known(unsigned cid) { return cid>=first_channel && cid<=last_channel && cid!=UINT32_MAX; }
static void header(uint8_t b[64],unsigned cid,unsigned cmd,unsigned n) { memset(b,0,64);putbe32(b,cid);b[4]=cmd;b[5]=n>>8;b[6]=n; }
static void error(unsigned cid,unsigned code) { uint8_t b[64];header(b,cid,0xbf,1);b[7]=code;hid_send(b); }
static int send_message(unsigned cid,unsigned cmd,const void *data,unsigned n) { const uint8_t *p=data;unsigned pos=0,seq=0;do { uint8_t b[64];unsigned h=pos?5:7;header(b,cid,pos?seq++:cmd,pos?0:n);unsigned z=n-pos;if(z>64-h) z=64-h;memcpy(b+h,p+pos,z);unsigned start=ticks();while(!hid_send(b)) { if((uint32_t)(ticks()-start)>1000 || reset_deferred) return 0;transport_wait(10); }pos+=z; }while(pos<n);return 1; }
void hid_reset(void) { if(executing) { cancelled=reset_deferred=1;return; }first_channel=last_channel+1;active=used=total=pending=resync=waiting=0;wipe(rx,sizeof(rx));session_reset();vault_reset(); }
int operation_cancelled(void) { return executing && cancelled; }
int operation_commit(void) { if(executing && !committed) { platform_poll();if(cancelled) return 0;committed=1; }return 1; }
void presence_status(int value) { unsigned previous=waiting;waiting=!!value;
#ifndef HOST_TEST
led_presence(value);
#endif
if(previous!=waiting) transport_progress();
}
int usb_is_executing(void) { return executing; }
void hid_receive(const uint8_t b[64]) {
    unsigned cid=be32(b);unsigned cmd=b[4];
    if(cmd==0x91) { if((executing==1 || pending) && (command==0x90 || command==0xc1) && cid==active && !b[5] && !b[6]) cancelled=1;return; }
    if(cmd==0x86 && !b[5] && b[6]==8 && known(cid) && (!active || cid==active)) { memcpy(nonce,b+7,8);active=cid;resync=1;if(executing) cancelled=1;return; }
    if(executing || pending) { if((cmd&128) && cid!=active) error(cid,known(cid) || (cid==UINT32_MAX && cmd==0x86)?6:0x0b);return; }
    if(cmd&128) {
        if(!known(cid) && !(cid==UINT32_MAX && cmd==0x86)) { error(cid,0x0b);return; }if(active && cid!=active) { error(cid,6);return; }
        unsigned n=((unsigned)b[5]<<8)|b[6];if(n>MAX_MSG) { error(cid,3);active=0;return; }active=cid;command=cmd;total=n;used=n<57?n:57;memcpy(rx,b+7,used);sequence=0;at=ticks();cancelled=0;
    }else { if(!active || cid!=active) return;if(cmd!=sequence++) { error(cid,4);active=used=total=0;return; }unsigned n=total-used;if(n>59) n=59;memcpy(rx+used,b+5,n);used+=n;at=ticks(); }
    if(used==total) { pending=1;keepalive_at=ticks(); }
}
void hid_poll(void) {
    if(executing) return;
    if(reset_deferred) { reset_deferred=0;active=pending=resync=0;session_reset();vault_reset();if(application_ready) storage_reload(); }
    if(resync) { resync=0;vault_channel_reset(active);session_reset();command=0x86;cancelled=0;total=used=8;memcpy(rx,nonce,8);pending=1; }
    if(!pending) { if(active && (uint32_t)(ticks()-at)>750) { error(active,5);active=0; }return; }
    if(!cancelled && startup_deferred()) { if((uint32_t)(ticks()-keepalive_at)>=100) { uint8_t b[64];header(b,active,0xbb,1);b[7]=1;if(hid_send(b)) keepalive_at=ticks(); }return; }
    pending=0;executing=1;committed=0;keepalive_at=ticks();keepalive_status=response_started=0;unsigned n=0,cid=active;
#ifndef HOST_TEST
    power_active(command==0x83 || (command==0x90 && total && rx[0]!=4) || (command==0xc0 && total && rx[0]!=0) || command==0xc1);
#endif
    if(cancelled && (command==0x90 || command==0xc1)) { if(command==0xc1) { response[0]=0x69;response[1]=0x85;n=2; }else { response[0]=0x2d;n=1; } }
    else if(command==0x86) { if(total!=8) error(cid,3);else { memcpy(response,rx,8);unsigned assigned=cid;if(cid==UINT32_MAX) { if(last_channel>=UINT32_MAX-1) { error(cid,6);goto done; }assigned=++last_channel; }putbe32(response+8,assigned);response[12]=2;response[13]=FIRMWARE_VERSION>>16;response[14]=(FIRMWARE_VERSION>>8)&255;response[15]=FIRMWARE_VERSION&255;response[16]=5;n=17; } }
    else if(command==0x88) { if(total) error(cid,3);else { led_wink();n=0; } }
    else if(command==0x81) { memcpy(response,rx,total);n=total; }
    else if(command==0x90 || command==0x83 || command==0xc0) {
        ctap_channel(cid);n=command==0x90?ctap_request(rx,total,response):command==0x83?u2f_request(rx,total,response):update_request(rx,total,response);
        if(cancelled && !committed) { session_reset();if(application_ready) storage_reload();response[0]=0x2d;n=1; }
    }else if(command==0xc1) { n=vault_request(cid,rx,total,response);if(cancelled && !committed) { vault_channel_reset(cid);response[0]=0x69;response[1]=0x85;n=2; } }else error(cid,1);
    response_started=1;if(n || command==0x81 || (command==0x88 && !total)) send_message(cid,command,response,n);
done: response_started=1;
#ifndef HOST_TEST
    platform_crypto_cleanup();power_active(0);
#endif
    wipe(rx,sizeof(rx));wipe(response,sizeof(response));executing=waiting=0;if(!resync) active=used=total=0;
}
unsigned transport_next_ms(void) { if(resync || reset_deferred) return 0;if(pending) return !cancelled && startup_deferred()?deadline_ms(ticks(),keepalive_at,100):0;unsigned wait=active?deadline_ms(ticks(),at,751):UINT32_MAX,next=vault_next_ms();return next<wait?next:wait; }
void transport_progress(void) { if(executing && response_started) return;transport_service();if(executing==2) ccid_keepalive();unsigned status=waiting?2:1;if(executing==1 && !response_started && !reset_deferred && (status!=keepalive_status || (uint32_t)(ticks()-keepalive_at)>=100)) { uint8_t b[64];header(b,active,0xbb,1);b[7]=status;if(hid_send(b)) { keepalive_at=ticks();keepalive_status=status; } } }
void platform_poll(void) { transport_progress();
#ifndef HOST_TEST
power_poll();
#endif
}
void usb_app_poll(void) { vault_poll();platform_poll();hid_poll();ccid_poll(); }
void session_reset(void) { ctap_reset_session(); }

int transport_external_begin(int switch_channel) { if(active || pending || executing || resync || reset_deferred) return 0;executing=2;response_started=0;cancelled=committed=waiting=0;if(switch_channel) ctap_channel(0xfffffffe);
#ifndef HOST_TEST
power_active(1);
#endif
return 1; }
void transport_external_cancel(void) { if(executing==2) cancelled=1; }
void transport_external_end(void) { if(executing!=2) return;response_started=1;
#ifndef HOST_TEST
platform_crypto_cleanup();power_active(0);
#endif
if(reset_deferred) { reset_deferred=0;session_reset();vault_reset();if(application_ready) storage_reload(); }executing=waiting=0; }
