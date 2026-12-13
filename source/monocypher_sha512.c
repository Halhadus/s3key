/* SPDX-License-Identifier: GPL-3.0-or-later. Ed25519 SHA-512 uses the hardware SHA backend. */
#include "authenticator.h"
#include "monocypher-ed25519.h"
void crypto_sha512_init(crypto_sha512_ctx *c) { mbedtls_sha512_init(c);if(mbedtls_sha512_starts(c,0)) crypto_fault=1; }
void crypto_sha512_update(crypto_sha512_ctx *c,const uint8_t *p,size_t n) { if(mbedtls_sha512_update(c,p,n)) crypto_fault=1; }
void crypto_sha512_final(crypto_sha512_ctx *c,uint8_t out[64]) { if(mbedtls_sha512_finish(c,out)) crypto_fault=1;mbedtls_sha512_free(c);if(crypto_fault) wipe(out,64); }
void crypto_sha512(uint8_t out[64],const uint8_t *p,size_t n) { crypto_sha512_ctx c;crypto_sha512_init(&c);crypto_sha512_update(&c,p,n);crypto_sha512_final(&c,out); }
