/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "authenticator.h"
#include "mbedtls/sha1.h"
#include "mbedtls/sha256.h"
#include "mbedtls/sha512.h"
#include "mbedtls/aes.h"
#include "tinycrypt/hmac_prng.h"
int crypto_fault;
static struct tc_hmac_prng_struct drbg;
static const uint8_t order[32]={0xff,0xff,0xff,0xff,0,0,0,0,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xbc,0xe6,0xfa,0xad,0xa7,0x17,0x9e,0x84,0xf3,0xb9,0xca,0xc2,0xfc,0x63,0x25,0x51};
void mbedtls_platform_zeroize(void *p,size_t n) { wipe(p,n); }
void hash256(const void *p,unsigned n,uint8_t out[32]) { if(mbedtls_sha256_ret(p,n,out,0)) crypto_fault=1; }
void hmac256(const void *k,unsigned kn,const void *p,unsigned n,uint8_t out[32]) {
    struct tc_hmac_state_struct h;if(!tc_hmac_set_key(&h,k,kn) || !tc_hmac_init(&h) || !tc_hmac_update(&h,p,n) || !tc_hmac_final(out,32,&h)) crypto_fault=1;wipe(&h,sizeof(h));
}
void hkdf256(const uint8_t key[32],const char *label,const void *context,unsigned n,uint8_t out[32]) {
    uint8_t zero[32]={0},prk[32],info[128];unsigned z=strlen(label);if(z>=sizeof(info) || n>=sizeof(info)-z) { crypto_fault=1;wipe(out,32);return; }hmac256(zero,32,key,32,prk);memcpy(info,label,z);if(n) memcpy(info+z,context,n);info[z+n]=1;hmac256(prk,32,info,z+n+1,out);wipe(prk,32);wipe(info,sizeof(info));
}
int aes_cbc_key(int enc,const uint8_t *key,unsigned bits,const uint8_t initial_iv[16],const void *in,unsigned n,void *out) {
    if(n%16 || n>MAX_MSG) return 0;mbedtls_aes_context ctx;uint8_t iv[16];memcpy(iv,initial_iv,16);mbedtls_aes_init(&ctx);
    int s=enc?mbedtls_aes_setkey_enc(&ctx,key,bits):mbedtls_aes_setkey_dec(&ctx,key,bits);if(!s) s=mbedtls_aes_crypt_cbc(&ctx,enc?MBEDTLS_AES_ENCRYPT:MBEDTLS_AES_DECRYPT,n,iv,in,out);mbedtls_aes_free(&ctx);wipe(iv,16);return !s;
}
int aes_cbc_iv(int enc,const uint8_t key[32],const uint8_t iv[16],const void *in,unsigned n,void *out) { return aes_cbc_key(enc,key,256,iv,in,n,out); }
int aes_cbc(int enc,const uint8_t key[32],const void *in,unsigned n,void *out) { uint8_t iv[16]={0};return aes_cbc_iv(enc,key,iv,in,n,out); }
static int less32(const uint8_t a[32],const uint8_t b[32]) { unsigned less=0,greater=0;for(unsigned i=0;i<32;i++) { unsigned undecided=1^(less|greater);less|=undecided&(a[i]<b[i]);greater|=undecided&(a[i]>b[i]); }return less; }
int p256_valid(const uint8_t d[32]) { unsigned any=0;for(unsigned i=0;i<32;i++) any|=d[i];return any && less32(d,order); }
int p256_point_canonical(const uint8_t q[64]) {
    static const uint8_t prime[32]={255,255,255,255,0,0,0,1,0,0,0,0,0,0,0,0,0,0,0,0,255,255,255,255,255,255,255,255,255,255,255,255};unsigned any=0;for(unsigned i=0;i<64;i++) any|=q[i];return any && less32(q,prime) && less32(q+32,prime);
}
unsigned signature_der(const uint8_t raw[64],uint8_t out[72]) {
    uint8_t b[72];unsigned z=2;for(unsigned j=0;j<2;j++) { unsigned start=j*32,end=start+32;while(start<end-1 && !raw[start]) start++;unsigned pad=!!(raw[start]&128);b[z++]=2;b[z++]=end-start+pad;if(pad) b[z++]=0;while(start<end) b[z++]=raw[start++]; }b[0]=0x30;b[1]=z-2;memcpy(out,b,z);wipe(b,72);return z;
}
