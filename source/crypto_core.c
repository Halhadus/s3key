/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "authenticator.h"
#include "mbedtls/aes.h"
#include "mbedtls/ccm.h"
#include "mbedtls/ecdh.h"
#include "mbedtls/ecdsa.h"
#include "mbedtls/md.h"
#include "mbedtls/sha256.h"
#include "runtime.h"
#include "transport.h"
#include "tinycrypt/hmac_prng.h"
int crypto_fault;
static struct tc_hmac_prng_struct drbg;
static unsigned generated;
static int entropy(uint8_t seed[48]) {
    static uint32_t previous;static unsigned have_previous;uint8_t raw[192];unsigned ones=0;if(!s3_entropy(raw,sizeof(raw))) { wipe(raw,sizeof(raw));return 0; }
    for(unsigned i=0;i<sizeof(raw);i+=4) { uint32_t v=le32(raw+i);if((have_previous && v==previous) || !v || v==UINT32_MAX) { wipe(raw,sizeof(raw));return 0; }previous=v;have_previous=1;ones+=__builtin_popcount(v); }
    int ok=ones>512 && ones<1024;if(ok) { uint8_t h[32];hash256(raw,128,seed);hash256(raw+128,64,h);memcpy(seed+32,h,16);wipe(h,32); }wipe(raw,sizeof(raw));return ok && !crypto_fault;
}
int crypto_init(void) { uint8_t seed[48];int ok=entropy(seed) && tc_hmac_prng_init(&drbg,(const uint8_t *)"S3Key-DRBG-v1",13) && tc_hmac_prng_reseed(&drbg,seed,sizeof(seed),0,0) && !crypto_fault;wipe(seed,sizeof(seed));crypto_fault=!ok;if(!ok) wipe(&drbg,sizeof(drbg));return ok; }
int random_bytes(void *p,unsigned n) {
    if(!n || n>65535 || crypto_fault) { if(p) wipe(p,n);return 0; }if(generated+n>=4096 || !generated) { uint8_t seed[48];int ok=entropy(seed) && tc_hmac_prng_reseed(&drbg,seed,48,0,0);wipe(seed,48);generated=0;if(!ok) crypto_fault=1; }
    if(crypto_fault || tc_hmac_prng_generate(p,n,&drbg)!=1 || crypto_fault) { crypto_fault=1;wipe(p,n);wipe(&drbg,sizeof(drbg));return 0; }generated+=n;return 1;
}
static int rng(void *unused,unsigned char *out,size_t n) { (void)unused;transport_progress();return n<=65535 && random_bytes(out,n)?0:-1; }
void hash256(const void *p,unsigned n,uint8_t out[32]) { if(mbedtls_sha256(p,n,out,0)) { crypto_fault=1;wipe(out,32); } }
void hmac256(const void *k,unsigned kn,const void *p,unsigned n,uint8_t out[32]) { if(mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),k,kn,p,n,out)) { crypto_fault=1;wipe(out,32); } }
void hkdf256(const uint8_t key[32],const char *label,const void *context,unsigned n,uint8_t out[32]) { uint8_t zero[32]={0},prk[32],info[128];unsigned z=strlen(label);if(z+n+1>sizeof(info)) { crypto_fault=1;wipe(out,32);return; }hmac256(zero,32,key,32,prk);memcpy(info,label,z);if(n) memcpy(info+z,context,n);info[z+n]=1;hmac256(prk,32,info,z+n+1,out);wipe(prk,32);wipe(info,sizeof(info)); }
int aes_cbc_key(int enc,const uint8_t *key,unsigned bits,const uint8_t initial_iv[16],const void *in,unsigned n,void *out) { if(n%16 || n>MAX_MSG || crypto_fault) return 0;mbedtls_aes_context c;uint8_t iv[16];memcpy(iv,initial_iv,16);mbedtls_aes_init(&c);int s=enc?mbedtls_aes_setkey_enc(&c,key,bits):mbedtls_aes_setkey_dec(&c,key,bits);if(!s) s=mbedtls_aes_crypt_cbc(&c,enc?MBEDTLS_AES_ENCRYPT:MBEDTLS_AES_DECRYPT,n,iv,in,out);mbedtls_aes_free(&c);wipe(iv,16);return !s; }
int aes_cbc_iv(int enc,const uint8_t key[32],const uint8_t iv[16],const void *in,unsigned n,void *out) { return aes_cbc_key(enc,key,256,iv,in,n,out); }
int aes_cbc(int enc,const uint8_t key[32],const void *in,unsigned n,void *out) { uint8_t iv[16]={0};return aes_cbc_iv(enc,key,iv,in,n,out); }
int ccm_bytes(int enc,const uint8_t key[32],const void *nonce,unsigned nn,const void *aad,unsigned an,const void *in,unsigned n,void *out,uint8_t tag[16]) { mbedtls_ccm_context c;mbedtls_ccm_init(&c);int s=mbedtls_ccm_setkey(&c,MBEDTLS_CIPHER_ID_AES,key,256);if(!s) s=enc?mbedtls_ccm_encrypt_and_tag(&c,n,nonce,nn,aad,an,in,out,tag,16):mbedtls_ccm_auth_decrypt(&c,n,nonce,nn,aad,an,in,out,tag,16);mbedtls_ccm_free(&c);if(s) wipe(out,n);return !s; }
int credential_ccm(int enc,const uint8_t key[32],const uint8_t rp[32],const uint8_t id[64],const uint8_t in[32],uint8_t out[32],uint8_t tag[16]) { uint8_t aad[36];memcpy(aad,id,4);memcpy(aad+4,rp,32);int ok=ccm_bytes(enc,key,id+4,12,aad,sizeof(aad),in,32,out,tag);wipe(aad,sizeof(aad));return ok; }
static int load_private(mbedtls_ecp_group *g,mbedtls_mpi *d,const uint8_t raw[32]) { return !mbedtls_ecp_group_load(g,MBEDTLS_ECP_DP_SECP256R1) && !mbedtls_mpi_read_binary(d,raw,32) && !mbedtls_ecp_check_privkey(g,d); }
static int load_public(mbedtls_ecp_group *g,mbedtls_ecp_point *q,const uint8_t raw[64]) { uint8_t b[65]={4};memcpy(b+1,raw,64);return !mbedtls_ecp_group_load(g,MBEDTLS_ECP_DP_SECP256R1) && !mbedtls_ecp_point_read_binary(g,q,b,sizeof(b)) && !mbedtls_ecp_check_pubkey(g,q); }
int p256_valid(const uint8_t raw[32]) { mbedtls_ecp_group g;mbedtls_mpi d;mbedtls_ecp_group_init(&g);mbedtls_mpi_init(&d);int ok=load_private(&g,&d,raw);mbedtls_mpi_free(&d);mbedtls_ecp_group_free(&g);return ok; }
int p256_point_canonical(const uint8_t raw[64]) { mbedtls_ecp_group g;mbedtls_ecp_point q;mbedtls_ecp_group_init(&g);mbedtls_ecp_point_init(&q);int ok=load_public(&g,&q,raw);mbedtls_ecp_point_free(&q);mbedtls_ecp_group_free(&g);return ok; }
int p256_public(const uint8_t raw[32],uint8_t out[64]) { mbedtls_ecp_group g;mbedtls_ecp_point q;mbedtls_mpi d;mbedtls_ecp_group_init(&g);mbedtls_ecp_point_init(&q);mbedtls_mpi_init(&d);uint8_t b[65];size_t n=0;int ok=!crypto_fault && load_private(&g,&d,raw) && !mbedtls_ecp_mul(&g,&q,&d,&g.G,rng,0) && !mbedtls_ecp_point_write_binary(&g,&q,MBEDTLS_ECP_PF_UNCOMPRESSED,&n,b,sizeof(b)) && n==65;if(ok) memcpy(out,b+1,64);else wipe(out,64);wipe(b,sizeof(b));mbedtls_mpi_free(&d);mbedtls_ecp_point_free(&q);mbedtls_ecp_group_free(&g);return ok; }
int p256_generate(uint8_t d[32],uint8_t q[64]) { for(unsigned i=0;i<32;i++) { if(!random_bytes(d,32)) return 0;if(p256_valid(d)) return p256_public(d,q); }wipe(d,32);return 0; }
int p256_verify(const uint8_t raw[64],const uint8_t h[32],const uint8_t sig[64]) { mbedtls_ecp_group g;mbedtls_ecp_point q;mbedtls_mpi r,s;mbedtls_ecp_group_init(&g);mbedtls_ecp_point_init(&q);mbedtls_mpi_init(&r);mbedtls_mpi_init(&s);int ok=!crypto_fault && load_public(&g,&q,raw) && !mbedtls_mpi_read_binary(&r,sig,32) && !mbedtls_mpi_read_binary(&s,sig+32,32) && !mbedtls_ecdsa_verify(&g,h,32,&q,&r,&s);mbedtls_mpi_free(&r);mbedtls_mpi_free(&s);mbedtls_ecp_point_free(&q);mbedtls_ecp_group_free(&g);return ok; }
int p256_sign(const uint8_t raw[32],const uint8_t h[32],uint8_t sig[64]) { mbedtls_ecp_group g;mbedtls_mpi d,r,s;mbedtls_ecp_group_init(&g);mbedtls_mpi_init(&d);mbedtls_mpi_init(&r);mbedtls_mpi_init(&s);uint8_t q[64];int ok=!crypto_fault && load_private(&g,&d,raw) && !mbedtls_ecdsa_sign(&g,&r,&s,&d,h,32,rng,0) && !mbedtls_mpi_write_binary(&r,sig,32) && !mbedtls_mpi_write_binary(&s,sig+32,32) && p256_public(raw,q) && p256_verify(q,h,sig);if(!ok) wipe(sig,64);wipe(q,64);mbedtls_mpi_free(&d);mbedtls_mpi_free(&r);mbedtls_mpi_free(&s);mbedtls_ecp_group_free(&g);return ok; }
int p256_ecdh(const uint8_t raw[32],const uint8_t peer[64],uint8_t out[32]) { mbedtls_ecp_group g;mbedtls_ecp_point q;mbedtls_mpi d,z;mbedtls_ecp_group_init(&g);mbedtls_ecp_point_init(&q);mbedtls_mpi_init(&d);mbedtls_mpi_init(&z);int ok=!crypto_fault && load_private(&g,&d,raw) && load_public(&g,&q,peer) && !mbedtls_ecdh_compute_shared(&g,&z,&q,&d,rng,0) && mbedtls_mpi_cmp_int(&z,0)>0 && !mbedtls_mpi_write_binary(&z,out,32);if(!ok) wipe(out,32);mbedtls_mpi_free(&d);mbedtls_mpi_free(&z);mbedtls_ecp_point_free(&q);mbedtls_ecp_group_free(&g);return ok; }
unsigned signature_der(const uint8_t raw[64],uint8_t out[72]) { uint8_t b[72];unsigned z=2;for(unsigned j=0;j<2;j++) { unsigned at=32*j,end=at+32;while(at<end-1 && !raw[at]) at++;unsigned pad=!!(raw[at]&128);b[z++]=2;b[z++]=end-at+pad;if(pad) b[z++]=0;while(at<end) b[z++]=raw[at++]; }b[0]=0x30;b[1]=z-2;memcpy(out,b,z);wipe(b,sizeof(b));return z; }
