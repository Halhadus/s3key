/* SPDX-License-Identifier: GPL-3.0-or-later. Native Flash and transport substitutions. */
#include "smartcard.h"
#include "ccid.h"
#include "crypto_service.h"
#include "mbedtls/ccm.h"
static uint8_t flash[OBJECT_SIZE],snapshot[OBJECT_SIZE],packets[64][CCID_MAX_MSG+80];
static unsigned lengths[64],packet_count,program_units,erase_count;
static uint8_t encrypted_blank[OBJECT_SIZE/4096],snapshot_blank[OBJECT_SIZE/4096];
static int remaining=-1,read_error,allow_presence=1,cancelled;
static uint32_t now;
int storage_ok=1,application_ready=1,recovery_mode,usb_configured=1;
unsigned boot_status;
#include "ccid.h"
int object_flash_read(unsigned offset,void *out,unsigned n) { if(read_error || offset>OBJECT_SIZE || n>OBJECT_SIZE-offset) return 0;memcpy(out,flash+offset,n);return 1; }
static int mutate(void) { if(!remaining) return 0;if(remaining>0) remaining--;return 1; }
int object_flash_write(unsigned offset,const void *input,unsigned n) { if(offset>OBJECT_SIZE || n>OBJECT_SIZE-offset || (offset&15) || (n&15)) return 0;const uint8_t *p=input;for(unsigned at=0;at<n;at+=16) { if(encrypted_blank[(offset+at)/4096] || !mutate()) return 0;for(unsigned i=0;i<16;i++) if(flash[offset+at+i]!=255) return 0;memcpy(flash+offset+at,p+at,16);program_units++; }return 1; }
int object_flash_erase(unsigned offset) { if(offset&4095 || offset>OBJECT_SIZE-4096 || !mutate()) return 0;memset(flash+offset,255,4096);encrypted_blank[offset/4096]=0;erase_count++;return 1; }
unsigned model_card_program_bytes(void) { return program_units*16; }
unsigned model_card_erase_count(void) { return erase_count; }
int ccm_bytes(int enc,const uint8_t key[32],const void *nonce,unsigned nn,const void *aad,unsigned an,const void *input,unsigned n,void *out,uint8_t tag[16]) { mbedtls_ccm_context c;mbedtls_ccm_init(&c);int r=mbedtls_ccm_setkey(&c,MBEDTLS_CIPHER_ID_AES,key,256);if(!r) r=enc?mbedtls_ccm_encrypt_and_tag(&c,n,nonce,nn,aad,an,input,out,tag,16):mbedtls_ccm_auth_decrypt(&c,n,nonce,nn,aad,an,input,out,tag,16);mbedtls_ccm_free(&c);if(r) wipe(out,n);return !r; }
int application_secret_seal(int enc,const uint8_t nonce[16],const uint8_t input[32],uint8_t out[32],uint8_t tag[16]) { uint8_t key[32];memset(key,0x37,32);return ccm_bytes(enc,key,nonce,12,"S3Key-objects-v1",16,input,32,out,tag); }
uint32_t ticks(void) { return ++now; }
void transport_wait(unsigned ms) { now+=ms; }
int operation_cancelled(void) { return cancelled; }
int operation_commit(void) { return !cancelled; }
int user_presence(unsigned timeout) { (void)timeout;return allow_presence && !cancelled; }
int user_presence_hold(unsigned timeout,unsigned hold) { (void)timeout;(void)hold;return allow_presence && !cancelled; }
int ccid_send(const uint8_t *p,unsigned n) { if(packet_count==64 || n>sizeof(packets[0])) return 0;memcpy(packets[packet_count],p,n);lengths[packet_count++]=n;return 1; }
int transport_external_begin(void) { return !cancelled; }
void transport_external_end(void) {}
void transport_external_cancel(void) { cancelled=1; }
void session_reset(void) {}
unsigned ctap_request(const uint8_t *p,unsigned n,uint8_t *out) { (void)p;(void)n;out[0]=0;return 1; }
unsigned u2f_request(const uint8_t *p,unsigned n,uint8_t *out) { (void)p;(void)n;return card_status(out,0x9000); }
void model_card_blank(void) { remaining=-1;read_error=cancelled=0;allow_presence=1;crypto_fault=0;now=packet_count=program_units=erase_count=0;memset(flash,255,sizeof(flash));memset(encrypted_blank,0,sizeof(encrypted_blank));objects_unload();smartcard_reset();ccid_reset(); }
void model_card_reboot(void) { remaining=-1;read_error=cancelled=crypto_fault=0;objects_unload();smartcard_reset();ccid_reset(); }
void model_card_encrypted_blank(void) { model_card_blank();memset(encrypted_blank,1,sizeof(encrypted_blank)); }
void model_card_snapshot(void) { memcpy(snapshot,flash,sizeof(flash));memcpy(snapshot_blank,encrypted_blank,sizeof(encrypted_blank)); }
void model_card_restore(void) { memcpy(flash,snapshot,sizeof(flash));memcpy(encrypted_blank,snapshot_blank,sizeof(encrypted_blank));model_card_reboot(); }
void model_card_cut(int n) { remaining=n; }
void model_card_read_error(int n) { read_error=n; }
void model_card_presence(int n) { allow_presence=n; }
void model_card_cancel(int n) { cancelled=n; }
void model_card_corrupt(unsigned offset) { if(offset<OBJECT_SIZE) flash[offset]^=1; }
unsigned model_card_flash(void *out) { memcpy(out,flash,sizeof(flash));return sizeof(flash); }
unsigned model_card_packet(void *out) { if(!packet_count) return 0;unsigned n=lengths[packet_count-1];memcpy(out,packets[packet_count-1],n);packet_count=0;return n; }
