/* SPDX-License-Identifier: GPL-3.0-or-later. RFC8032 PureEd25519 software backend; ESP32-S3 has no ECC peripheral. */
#include "authenticator.h"
#ifndef HOST_TEST
#include "crypto_service.h"
#else
int s3_p384_seed(const uint8_t seed[32],uint8_t scalar[48]);
int s3_ec_public(unsigned,const uint8_t *,uint8_t *);
int s3_ec_sign(unsigned,const uint8_t *,const uint8_t *,size_t,uint8_t *);
int s3_digest(int,const void *,size_t,uint8_t *);
unsigned s3_der_signature(const uint8_t *,unsigned,uint8_t *);
#define S3_EC_P384 3
#define MBEDTLS_MD_SHA384 7
#endif
#include "monocypher.h"
#include "monocypher-ed25519.h"

int ed_public(const uint8_t seed[32],uint8_t q[32]) { uint8_t copy[32],key[64];memcpy(copy,seed,32);crypto_ed25519_key_pair(key,q,copy);wipe(key,64);wipe(copy,32);stack_clear_unused();if(crypto_fault) wipe(q,32);return !crypto_fault; }
int ed_sign(const uint8_t seed[32],const void *message,unsigned n,uint8_t signature[64]) {
    uint8_t copy[32],key[64],q[32],check[64];memcpy(copy,seed,32);crypto_ed25519_key_pair(key,q,copy);crypto_ed25519_sign(signature,key,message,n);crypto_ed25519_sign(check,key,message,n);int ok=!crypto_fault && equal(signature,check,64) && !crypto_ed25519_check(signature,q,message,n) && !crypto_fault;if(!ok) wipe(signature,64);wipe(key,64);wipe(q,32);wipe(copy,32);wipe(check,64);stack_clear_unused();return ok;
}
int credential_algorithm(const Credential *c) { return c->algorithm==1?-8:c->algorithm==2?-35:-7; }
unsigned credential_public_size(const Credential *c) { return c->algorithm==1?32:c->algorithm==2?96:64; }
int credential_public(const Credential *c,uint8_t q[96]) { if(c->algorithm==1) { wipe(q,96);return ed_public(c->private_key,q); }if(c->algorithm==2) { uint8_t d[48];int ok=s3_p384_seed(c->private_key,d) && s3_ec_public(S3_EC_P384,d,q);wipe(d,48);return ok; }return p256_public(c->private_key,q); }
unsigned credential_sign(const Credential *c,const void *p,unsigned n,uint8_t signature[104]) { if(c->algorithm==1) return ed_sign(c->private_key,p,n,signature)?64:0;if(c->algorithm==2) { uint8_t d[48],h[48],raw[96];int ok=s3_p384_seed(c->private_key,d) && s3_digest(MBEDTLS_MD_SHA384,p,n,h) && s3_ec_sign(S3_EC_P384,d,h,48,raw);unsigned z=ok?s3_der_signature(raw,48,signature):0;wipe(d,48);wipe(h,48);wipe(raw,96);return z; }uint8_t h[32],raw[64];hash256(p,n,h);int ok=p256_sign(c->private_key,h,raw);unsigned len=ok?signature_der(raw,signature):0;wipe(h,32);wipe(raw,64);return len; }

int ed_selftest(void) {
    static const uint8_t seed[32]={0x9d,0x61,0xb1,0x9d,0xef,0xfd,0x5a,0x60,0xba,0x84,0x4a,0xf4,0x92,0xec,0x2c,0xc4,0x44,0x49,0xc5,0x69,0x7b,0x32,0x69,0x19,0x70,0x3b,0xac,0x3,0x1c,0xae,0x7f,0x60};
    static const uint8_t public_key[32]={0xd7,0x5a,0x98,0x1,0x82,0xb1,0xa,0xb7,0xd5,0x4b,0xfe,0xd3,0xc9,0x64,0x7,0x3a,0xe,0xe1,0x72,0xf3,0xda,0xa6,0x23,0x25,0xaf,0x2,0x1a,0x68,0xf7,0x7,0x51,0x1a};
    static const uint8_t expected[64]={0xe5,0x56,0x43,0x0,0xc3,0x60,0xac,0x72,0x90,0x86,0xe2,0xcc,0x80,0x6e,0x82,0x8a,0x84,0x87,0x7f,0x1e,0xb8,0xe5,0xd9,0x74,0xd8,0x73,0xe0,0x65,0x22,0x49,0x1,0x55,0x5f,0xb8,0x82,0x15,0x90,0xa3,0x3b,0xac,0xc6,0x1e,0x39,0x70,0x1c,0xf9,0xb4,0x6b,0xd2,0x5b,0xf5,0xf0,0x59,0x5b,0xbe,0x24,0x65,0x51,0x41,0x43,0x8e,0x7a,0x10,0xb};
    uint8_t q[32],sig[64];int ok=ed_public(seed,q) && equal(q,public_key,32) && ed_sign(seed,"",0,sig) && equal(sig,expected,64);wipe(q,32);wipe(sig,64);return ok;
}
