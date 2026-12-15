/* SPDX-License-Identifier: GPL-3.0-or-later. Test-only hardware substitution. */
#include "authenticator.h"
#include "monocypher-ed25519.h"
#include "mbedtls/sha256.h"
#include <openssl/bn.h>
#include <openssl/ec.h>
#include <openssl/ecdsa.h>
#include <openssl/obj_mac.h>
#include <openssl/rand.h>
uint8_t owner_public_key[64];
int recovery_mode;
void host_presence(unsigned);
int application_ready=1;
unsigned boot_status;
int usb_configured=1;
#define HOST_FLASH_LOW STORE_BASE
#define HOST_FLASH_HIGH STORE_END
static uint8_t flash_bytes[0x400000],flash_programmed[0x400000/16];
static uint32_t clock_ms;
static uint8_t blob_buffer[BLOB_BANK_SIZE];
void *platform_blob_buffer(void) { return blob_buffer; }
static unsigned erases[1024],programs,read_fault_start,read_fault_length;
static long budget=-1;
static int signing_fault;
static unsigned sha_failure;
void host_sha_failure(unsigned stage) { sha_failure=stage; }
int __real_mbedtls_sha256_starts_ret(mbedtls_sha256_context *,int);
int __real_mbedtls_sha256_update_ret(mbedtls_sha256_context *,const unsigned char *,size_t);
int __real_mbedtls_sha256_finish_ret(mbedtls_sha256_context *,unsigned char *);
int __wrap_mbedtls_sha256_starts_ret(mbedtls_sha256_context *c,int is224) { return sha_failure==1?-1:__real_mbedtls_sha256_starts_ret(c,is224); }
int __wrap_mbedtls_sha256_update_ret(mbedtls_sha256_context *c,const unsigned char *p,size_t n) { return sha_failure==2?-1:__real_mbedtls_sha256_update_ret(c,p,n); }
int __wrap_mbedtls_sha256_finish_ret(mbedtls_sha256_context *c,unsigned char *out) { return sha_failure==3?-1:__real_mbedtls_sha256_finish_ret(c,out); }
static unsigned ed_sign_fault_pass,ed_sign_calls;
void host_ed_sign_fault(unsigned pass) { ed_sign_fault_pass=pass;ed_sign_calls=0; }
unsigned host_ed_sign_calls(void) { return ed_sign_calls; }
void __real_crypto_ed25519_sign(uint8_t signature[64],const uint8_t key[64],const uint8_t *message,size_t n);
void __wrap_crypto_ed25519_sign(uint8_t signature[64],const uint8_t key[64],const uint8_t *message,size_t n) { __real_crypto_ed25519_sign(signature,key,message,n);ed_sign_calls++;if(ed_sign_fault_pass && ed_sign_calls==ed_sign_fault_pass) signature[0]^=1; }
static unsigned profile_hashes,profile_pending,profile_max,profile_polls,profile_reads4;
void host_profile_reset(void) { profile_hashes=profile_pending=profile_max=profile_polls=profile_reads4=0; }
unsigned host_profile_reads4(void) { return profile_reads4; }
unsigned host_profile_hashes(void) { return profile_hashes; }
unsigned host_profile_polls(void) { return profile_polls; }
unsigned host_profile_max(void) { return profile_pending>profile_max?profile_pending:profile_max; }
void __real_hash256(const void *p,unsigned n,uint8_t out[32]);
void __wrap_hash256(const void *p,unsigned n,uint8_t out[32]) { profile_hashes++;profile_pending++;__real_hash256(p,n,out); }
void host_sign_fault(int value) { signing_fault=value; }
uint32_t ticks(void) { return clock_ms; }
void host_advance(unsigned ms) { clock_ms+=ms;
    ctap_poll(clock_ms);
}
void platform_poll(void) {
    if(profile_pending>profile_max) profile_max=profile_pending;profile_pending=0;profile_polls++;
}
int operation_cancelled(void) { return 0; }
int operation_commit(void) { return 1; }
void usb_app_init(void) {}
void usb_app_poll(void) {}
int crypto_init(void) { crypto_fault=0;return 1; }
int random_bytes(void *p,unsigned n) { return RAND_bytes(p,n)==1; }
static EC_KEY *key_from(const uint8_t *d,const uint8_t *q) {
    EC_KEY *k=EC_KEY_new_by_curve_name(NID_X9_62_prime256v1);if(!k) return 0;BIGNUM *b=0;EC_POINT *point=EC_POINT_new(EC_KEY_get0_group(k));int ok=point!=0;
    if(d) { b=BN_bin2bn(d,32,0);ok=ok && b && EC_KEY_set_private_key(k,b) && EC_POINT_mul(EC_KEY_get0_group(k),point,b,0,0,0); }
    else { uint8_t encoded[65];encoded[0]=4;memcpy(encoded+1,q,64);ok=ok && EC_POINT_oct2point(EC_KEY_get0_group(k),point,encoded,65,0) && !EC_POINT_is_at_infinity(EC_KEY_get0_group(k),point) && EC_POINT_is_on_curve(EC_KEY_get0_group(k),point,0); }
    if(ok) ok=EC_KEY_set_public_key(k,point);BN_clear_free(b);EC_POINT_free(point);if(!ok) { EC_KEY_free(k);return 0; }return k;
}
int p256_public(const uint8_t d[32],uint8_t q[64]) { if(!p256_valid(d)) return 0;EC_KEY *k=key_from(d,0);if(!k) return 0;uint8_t b[65];int ok=EC_POINT_point2oct(EC_KEY_get0_group(k),EC_KEY_get0_public_key(k),POINT_CONVERSION_UNCOMPRESSED,b,65,0)==65;if(ok) memcpy(q,b+1,64);EC_KEY_free(k);return ok; }
int p256_generate(uint8_t d[32],uint8_t q[64]) { do { if(!random_bytes(d,32)) return 0; }while(!p256_valid(d));return p256_public(d,q); }
int p256_sign(const uint8_t d[32],const uint8_t h[32],uint8_t out[64]) { if(signing_fault) return 0;EC_KEY *k=key_from(d,0);if(!k) return 0;ECDSA_SIG *s=ECDSA_do_sign(h,32,k);int ok=s!=0;if(s) { const BIGNUM *r,*v;ECDSA_SIG_get0(s,&r,&v);ok=BN_bn2binpad(r,out,32)==32 && BN_bn2binpad(v,out+32,32)==32; }ECDSA_SIG_free(s);EC_KEY_free(k);return ok; }
int p256_verify(const uint8_t q[64],const uint8_t h[32],const uint8_t raw[64]) { EC_KEY *k=key_from(0,q);if(!k) return 0;ECDSA_SIG *s=ECDSA_SIG_new();ECDSA_SIG_set0(s,BN_bin2bn(raw,32,0),BN_bin2bn(raw+32,32,0));int ok=ECDSA_do_verify(h,32,s,k)==1;ECDSA_SIG_free(s);EC_KEY_free(k);return ok; }
int p256_ecdh(const uint8_t d[32],const uint8_t q[64],uint8_t out[32]) { EC_KEY *k=key_from(d,0),*peer=key_from(0,q);int ok=k && peer && ECDH_compute_key(out,32,EC_KEY_get0_public_key(peer),k,0)==32;EC_KEY_free(k);EC_KEY_free(peer);return ok; }
extern void update_host_reset(void);
void ctap_test_power_cycle(void);
static uint8_t erased_known[1024];
void host_init(void) { memset(erased_known,0,sizeof(erased_known)); host_presence(1); memset(flash_bytes,255,sizeof(flash_bytes));memset(flash_programmed,0,sizeof(flash_programmed));memset(erases,0,sizeof(erases));programs=read_fault_length=0;clock_ms=0;budget=-1;signing_fault=sha_failure=0;host_ed_sign_fault(0);boot_status=0;crypto_fault=recovery_mode=0;wipe(owner_public_key,64);update_host_reset();session_reset();ctap_test_power_cycle();storage_load(); }
void host_reboot(void) { memset(erased_known,0,sizeof(erased_known)); clock_ms=0;budget=-1;signing_fault=sha_failure=0;host_ed_sign_fault(0);boot_status=0;crypto_fault=recovery_mode=0;update_host_reset();session_reset();ctap_test_power_cycle();storage_load(); }
void host_budget(long bytes) { budget=bytes; }
static int consume(void) { if(!budget) return 0;if(budget>0) budget--;return 1; }
void host_read_fault(unsigned a,unsigned n) { read_fault_start=a;read_fault_length=n; }
int flash_read_safe(unsigned a,void *p,unsigned n) { if(n==4) profile_reads4++; if(a<STORE_BASE || a>STORE_END || n>STORE_END-a || (n && read_fault_length && a<read_fault_start+read_fault_length && read_fault_start<a+n)) return 0;memcpy(p,flash_bytes+a,n);return 1; }
int flash_erase_safe(unsigned a) { if(a-HOST_FLASH_LOW>=HOST_FLASH_HIGH-HOST_FLASH_LOW || (a&4095)) return 0;if(erased_known[a/4096]) return 1;erases[a/4096]++;memset(flash_programmed+a/16,0,256);for(unsigned i=0;i<4096;i++) { if(!consume()) return 0;flash_bytes[a+i]=255; }erased_known[a/4096]=1;return 1; }
int flash_write_safe(unsigned a,const void *p,unsigned n) { unsigned padded=(n+15)&~15u;if(a-HOST_FLASH_LOW>=HOST_FLASH_HIGH-HOST_FLASH_LOW || (a&15) || padded>HOST_FLASH_HIGH-a) return 0;programs++;for(unsigned at=0;at<padded;at+=16) erased_known[(a+at)/4096]=0;const uint8_t *src=p;for(unsigned i=0;i<padded;i++) { if(!(i&15)) { if(flash_programmed[(a+i)/16]) return 0;flash_programmed[(a+i)/16]=1; }if(!consume()) return 0;uint8_t v=i<n?src[i]:255;flash_bytes[a+i]&=v; }return 1; }

void host_load(unsigned a,const void *p,unsigned n) { memset(erased_known,0,sizeof(erased_known)); if(a<=sizeof(flash_bytes) && n<=sizeof(flash_bytes)-a) { memcpy(flash_bytes+a,p,n);for(unsigned at=a&~15u;at<a+n;at+=16) { unsigned any=0;for(unsigned j=0;j<16;j++) any|=flash_bytes[at+j]!=255;flash_programmed[at/16]=any; } } }
int host_raw_read(unsigned a,void *p,unsigned n) { if(a>sizeof(flash_bytes) || n>sizeof(flash_bytes)-a) return 0;memcpy(p,flash_bytes+a,n);return 1; }
void host_owner(const void *p) { memcpy(owner_public_key,p,64); }
unsigned host_state_size(void) { return sizeof(state); }
unsigned host_counter(void) { return state.sign_counter; }
void host_set_counter(unsigned n) { state.sign_counter=n; }
int host_storage_ok(void) { return storage_ok; }

unsigned host_pin_set(void) { return state.fido_pin_set; }

void host_master_key(void *out) { memcpy(out,state.master_key,32); }

unsigned host_erase_count(unsigned sector) { return sector<1024?erases[sector]:0; }
void host_encode_uint32(uint32_t value,void *out) { Writer w={out,(uint8_t *)out+16,0};cb_head(&w,0,value); }

unsigned host_program_count(void) { return programs; }

static unsigned presence_result=1,presence_calls;
void host_presence(unsigned result) { presence_result=result;presence_calls=0; }
unsigned host_presence_calls(void) { return presence_calls; }
int user_presence(unsigned timeout_ms) { (void)timeout_ms;presence_calls++;return presence_result; }
void presence_status(int waiting) { (void)waiting; }
void stack_clear_unused(void) {}
int hardware_harden(void) { return 1; }
int hardware_secure_state(void) { return 1; }
int hardware_aes128(const uint8_t k[16],const uint8_t in[16],uint8_t out[16]) { uint8_t iv[16]={0};return aes_cbc_key(1,k,128,iv,in,16,out); }
unsigned hardware_health(uint8_t *out) { memset(out,0,64);return 64; }
void update_host_reset(void) {}
unsigned update_request(const uint8_t *p,unsigned n,uint8_t *out) { (void)p;(void)n;out[0]=1;return 1; }



void session_reset(void) { ctap_reset_session(); }

int user_presence_hold(unsigned timeout,unsigned hold) { (void)hold;return user_presence(timeout); }

int s3_root_hmac(unsigned key,const void *input,size_t n,uint8_t out[32]) { uint8_t root[32];if(key) return 0;memset(root,0x47,32);hmac256(root,32,input,n,out);wipe(root,32);return 1; }
