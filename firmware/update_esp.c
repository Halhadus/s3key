/* SPDX-License-Identifier: GPL-3.0-or-later. Owner authorization precedes OTA erase. */
#include "key.h"
#include "transport.h"
#include "power.h"
#include "owner_key.h"
#include "sdkconfig.h"
#include "esp_ota_ops.h"
#include "esp_app_desc.h"
#include "mbedtls/sha256.h"
static esp_ota_handle_t handle;
static const esp_partition_t *target;
static uint32_t length,offset,version,updated_at,restart_at;
static unsigned active,ready,restart_pending;
static uint8_t expected[32];
static mbedtls_sha256_context digest;
static int parse_version(const char *s,uint32_t *version) { uint32_t value=0;for(unsigned part=0;part<3;part++) { unsigned n=0;if(*s<'0' || *s>'9') return 0;do { n=n*10+(*s++-'0');if(n>255) return 0; }while(*s>='0' && *s<='9');value=(value<<8)|n;if(part<2) { if(*s++!='.') return 0; }else if(*s) return 0; }*version=value;return 1; }
static void abort_update(void) { if(active) esp_ota_abort(handle);active=ready=restart_pending=0;offset=0;mbedtls_sha256_free(&digest);wipe(expected,32); }
unsigned update_next_ms(void) { uint32_t now=ticks();unsigned wait=active?deadline_ms(now,updated_at,30001):UINT32_MAX;if(restart_pending) { unsigned restart=deadline_ms(now,restart_at,500);if(restart<wait) wait=restart; }return wait; }
void update_tick(void) { if(active && (uint32_t)(ticks()-updated_at)>30000) abort_update();if(restart_pending && (uint32_t)(ticks()-restart_at)>=500) { restart_pending=0;board_reboot(); } }
unsigned update_request(const uint8_t *p,unsigned n,uint8_t *out) {
    out[0]=1;if(!n || n>MAX_MSG) return 1;update_tick();unsigned op=*p++;n--;
    if(!op && !n) { out[0]=0;return 1+hardware_health(out+1); }
    if(crypto_fault) return 1;
    if(op==1) {
        if(n!=112 || !equal(p,"S3U1",4)) return 1;uint8_t hash[32];hash256(p,48,hash);int valid=p256_verify(owner_public_key,hash,p+48);wipe(hash,32);if(!valid) { out[0]=2;return 1; }
        uint32_t size=le32(p+4),v=le32(p+8),reserved=le32(p+12);const esp_partition_t *next=esp_ota_get_next_update_partition(0);
        if(!next || size<1024 || size>next->size || reserved) { out[0]=3;return 1; }
        abort_update();ready=0;length=size;version=v;target=next;memcpy(expected,p+16,32);
        if(esp_ota_begin(target,length,&handle)!=ESP_OK) return 1;active=1;offset=0;updated_at=ticks();mbedtls_sha256_init(&digest);if(mbedtls_sha256_starts(&digest,0)) { abort_update();return 1; }out[0]=0;return 1;
    }
    if(op==2 && active && n>4 && le32(p)==offset && n-4<=length-offset) { if(esp_ota_write(handle,p+4,n-4)!=ESP_OK || mbedtls_sha256_update(&digest,p+4,n-4)) { abort_update();return 1; }offset+=n-4;updated_at=ticks();out[0]=0;return 1; }
    if(op==3 && !n && active && offset==length) {
        uint8_t hash[32];int ok=!mbedtls_sha256_finish(&digest,hash) && equal(hash,expected,32);wipe(hash,32);if(!ok) { abort_update();out[0]=2;return 1; }
        esp_err_t result=esp_ota_end(handle);active=0;mbedtls_sha256_free(&digest);if(result!=ESP_OK) return 1;esp_app_desc_t desc;
        if(esp_ota_get_partition_description(target,&desc)!=ESP_OK || !memchr(desc.project_name,0,sizeof(desc.project_name)) || strcmp(desc.project_name,"s3key") || desc.secure_version) { out[0]=3;return 1; }
        uint32_t parsed;if(!memchr(desc.version,0,sizeof(desc.version)) || !parse_version(desc.version,&parsed) || parsed!=version) { out[0]=3;return 1; }
        if(esp_ota_set_boot_partition(target)!=ESP_OK) return 1;ready=1;wipe(expected,32);out[0]=0;return 1;
    }
    if(op==4 && !n && ready) { restart_at=ticks();restart_pending=1;out[0]=0;return 1; }
    if(op==6 && !n) { abort_update();out[0]=0;return 1; }
    return 1;
}
