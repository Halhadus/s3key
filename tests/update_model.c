/* SPDX-License-Identifier: GPL-3.0-or-later. OTA API fault model. */
#include "key.h"
#include "esp_ota_ops.h"
#include <openssl/sha.h>
#include <stdio.h>
#include <openssl/ec.h>
#include <openssl/ecdsa.h>
#include <openssl/obj_mac.h>
static uint32_t now,image_version;
static unsigned counts[6],fail_phase,sv;
static const esp_partition_t part={0x160000,0x140000};
int crypto_fault;
void model_reset(void) { now=fail_phase=sv=crypto_fault=0;image_version=FIRMWARE_VERSION;memset(counts,0,sizeof(counts)); }
void model_owner(const void *p) { memcpy(owner_public_key,p,64); }
void model_fail(unsigned value) { fail_phase=value; }
void model_version(unsigned value) { image_version=value; }
void model_advance(unsigned value) { now+=value; }
unsigned model_count(unsigned i) { return i<6?counts[i]:0; }
uint32_t ticks(void) { return now; }
void hash256(const void *p,unsigned n,uint8_t out[32]) { SHA256(p,n,out); }
int p256_verify(const uint8_t raw[64],const uint8_t h[32],const uint8_t signature[64]) { EC_KEY *k=EC_KEY_new_by_curve_name(NID_X9_62_prime256v1);EC_POINT *p=EC_POINT_new(EC_KEY_get0_group(k));uint8_t encoded[65]={4};memcpy(encoded+1,raw,64);ECDSA_SIG *s=ECDSA_SIG_new();ECDSA_SIG_set0(s,BN_bin2bn(signature,32,0),BN_bin2bn(signature+32,32,0));int ok=EC_POINT_oct2point(EC_KEY_get0_group(k),p,encoded,65,0) && EC_KEY_set_public_key(k,p) && ECDSA_do_verify(h,32,s,k)==1;ECDSA_SIG_free(s);EC_POINT_free(p);EC_KEY_free(k);return ok; }
const esp_partition_t *esp_ota_get_next_update_partition(const void *p) { (void)p;return &part; }
int esp_ota_begin(const esp_partition_t *p,size_t n,esp_ota_handle_t *h) { (void)p;(void)n;*h=1;counts[0]++;return fail_phase==1?-1:0; }
int esp_ota_write(esp_ota_handle_t h,const void *p,size_t n) { (void)h;(void)p;(void)n;counts[1]++;return fail_phase==2?-1:0; }
int esp_ota_end(esp_ota_handle_t h) { (void)h;counts[2]++;return fail_phase==3?-1:0; }
int esp_ota_abort(esp_ota_handle_t h) { (void)h;counts[3]++;return 0; }
int esp_ota_get_partition_description(const esp_partition_t *p,esp_app_desc_t *d) { (void)p;memset(d,0,sizeof(*d));strcpy(d->project_name,fail_phase==4?"other":"s3key");if(fail_phase==6) memset(d->project_name,'X',sizeof(d->project_name));snprintf(d->version,sizeof(d->version),"%u.%u.%u",image_version>>16,(image_version>>8)&255,image_version&255);if(fail_phase==7) strcpy(d->version,"99999999999999999999999999999.0.0");d->secure_version=sv;return 0; }
int esp_ota_set_boot_partition(const esp_partition_t *p) { (void)p;counts[4]++;return fail_phase==5?-1:0; }
unsigned hardware_health(uint8_t *out) { memset(out,0,64);return 64; }
void board_reboot(void) { counts[5]++; }
