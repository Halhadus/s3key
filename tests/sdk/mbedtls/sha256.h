#pragma once
#include <openssl/sha.h>
#include <string.h>
typedef struct { SHA256_CTX ctx; } mbedtls_sha256_context;
static inline void mbedtls_sha256_init(mbedtls_sha256_context *c) { memset(c,0,sizeof(*c)); }
static inline void mbedtls_sha256_free(mbedtls_sha256_context *c) { memset(c,0,sizeof(*c)); }
static inline int mbedtls_sha256_starts(mbedtls_sha256_context *c,int mode) { (void)mode;return SHA256_Init(&c->ctx)?0:-1; }
static inline int mbedtls_sha256_update(mbedtls_sha256_context *c,const void *p,size_t n) { return SHA256_Update(&c->ctx,p,n)?0:-1; }
static inline int mbedtls_sha256_finish(mbedtls_sha256_context *c,unsigned char *out) { return SHA256_Final(out,&c->ctx)?0:-1; }
