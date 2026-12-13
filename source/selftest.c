/* SPDX-License-Identifier: GPL-3.0-or-later. Boot-time crypto known-answer tests. */
#include "authenticator.h"
#include "crypto_service.h"
#include "crypto_adapters.h"
static const uint8_t sha384[]={203,0,117,63,69,163,94,139,181,160,61,105,154,198,80,7,39,44,50,171,14,222,209,99,26,139,96,90,67,255,91,237,128,134,7,43,161,231,204,35,88,186,236,161,52,200,37,167};
static const uint8_t sha512[]={221,175,53,161,147,97,122,186,204,65,115,73,174,32,65,49,18,230,250,78,137,169,126,162,10,158,238,230,75,85,211,154,33,146,153,42,39,79,193,168,54,186,60,35,163,254,235,189,69,77,68,35,100,60,232,14,42,154,201,79,165,76,164,159};
static const uint8_t sha512_224[]={70,52,39,15,112,123,106,84,218,174,117,48,70,8,66,226,14,55,237,38,92,238,233,164,62,137,36,170};
static const uint8_t sha512_256[]={83,4,142,38,129,148,30,249,155,46,41,183,107,76,125,171,228,194,208,198,52,252,109,70,224,226,241,49,7,231,175,35};
static const uint8_t aes128[]={105,196,224,216,106,123,4,48,216,205,183,128,112,180,197,90};
static const uint8_t aes192[]={221,169,124,164,134,76,223,224,110,175,112,160,236,13,113,145};
static const uint8_t aes256[]={142,162,183,202,81,103,69,191,234,252,73,144,75,73,96,137};
int crypto_extended_selftest(void) { uint8_t h[64],key[32],plain[16],cipher[16],back[16],d[48],q[96],sig[96];int ok=s3_digest(MBEDTLS_MD_SHA384,"abc",3,h) && equal(h,sha384,48) && s3_digest(MBEDTLS_MD_SHA512,"abc",3,h) && equal(h,sha512,64) && s3_sha512_t(224,"abc",3,h) && equal(h,sha512_224,28) && s3_sha512_t(256,"abc",3,h) && equal(h,sha512_256,32);for(unsigned i=0;i<32;i++) key[i]=i;for(unsigned i=0;i<16;i++) plain[i]=17*i;for(unsigned bits=128;ok && bits<=256;bits+=64) { const uint8_t *expected=bits==128?aes128:bits==192?aes192:aes256;ok=s3_aes(S3_AES_ECB,1,key,bits,0,plain,16,cipher) && equal(cipher,expected,16) && s3_aes(S3_AES_ECB,0,key,bits,0,cipher,16,back) && equal(back,plain,16); }if(ok) ok=s3_ec_generate(S3_EC_P384,d,q) && s3_digest(MBEDTLS_MD_SHA384,"S3Key-selftest",14,h) && s3_ec_sign(S3_EC_P384,d,h,48,sig) && s3_ec_verify(S3_EC_P384,q,h,48,sig);wipe(h,sizeof(h));wipe(key,sizeof(key));wipe(plain,sizeof(plain));wipe(cipher,sizeof(cipher));wipe(back,sizeof(back));wipe(d,sizeof(d));wipe(q,sizeof(q));wipe(sig,sizeof(sig));return ok && !crypto_fault; }
