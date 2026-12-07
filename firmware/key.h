/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#define RAM
#include "release.h"
#include "layout.h"
#define FIDO_SLOTS 1024u
#define CREDENTIAL_ID_SIZE 64
#define MAX_MSG 2048
#define FIDO_BASE APP_BASE
#define FIDO_SIZE APP_SIZE
#define SCRATCH 0u
#define MANIFEST_A 0u
#define MANIFEST_B 0x1000u
typedef struct { uint8_t id[CREDENTIAL_ID_SIZE], rp[32], private_key[32], user[64], secret[64], rp_id[253], rp_name[64], user_name[64], display_name[64], blob[64], large_key[32]; uint8_t user_len, resident, used, has_hmac, protection, blob_len, rp_len, name_len, display_len, has_large, rp_name_len,algorithm,has_payment; uint32_t created;uint16_t id_len,source;uint8_t external,backed_up; } Credential;
typedef struct { uint8_t serial[8], fido_pin[16], fido_pin_set, fido_retries, always_uv, min_pin, pin_len, force_change; uint8_t min_rps[8][32], min_rp_count; uint32_t sign_counter; uint8_t master_key[32],persistent_tokens[2][32],device_id[16],store_state[16]; uint8_t pin_complexity,metadata_protocol,exportable;  uint32_t large_len; } KeyState;
extern KeyState state;
extern uint8_t io[MAX_MSG+80];
extern int storage_ok, crypto_fault, usb_configured, recovery_mode, application_ready;
extern unsigned boot_status;
void wipe(void *p, unsigned n);
int equal(const void *a, const void *b, unsigned n);
uint16_t be16(const uint8_t *p);
uint32_t be32(const uint8_t *p);
uint32_t le32(const uint8_t *p);
void putbe32(uint8_t *p, uint32_t n);
void putle32(uint8_t *p, uint32_t n);
RAM uint32_t crc32_update(uint32_t c, const void *p, unsigned n);
uint32_t ticks(void);
void platform_poll(void);
int random_bytes(void *p, unsigned n);
int crypto_init(void);
void hash256(const void *p, unsigned n, uint8_t out[32]);
int credential_ccm(int,const uint8_t[32],const uint8_t[32],const uint8_t[64],const uint8_t[32],uint8_t[32],uint8_t[16]);
void hkdf256(const uint8_t key[32],const char *label,const void *context,unsigned n,uint8_t out[32]);
void hmac256(const void *k, unsigned kn, const void *p, unsigned n, uint8_t out[32]);
int aes_cbc(int enc, const uint8_t key[32], const void *in, unsigned n, void *out);
int p256_generate(uint8_t d[32], uint8_t q[64]);
int p256_public(const uint8_t d[32], uint8_t q[64]);
int p256_sign(const uint8_t d[32], const uint8_t digest[32], uint8_t signature[64]);
int p256_verify(const uint8_t q[64], const uint8_t digest[32], const uint8_t signature[64]);
int p256_ecdh(const uint8_t d[32], const uint8_t q[64], uint8_t secret[32]);
int p256_valid(const uint8_t d[32]);
int p256_point_canonical(const uint8_t q[64]);
int hardware_aes128(const uint8_t key[16],const uint8_t in[16],uint8_t out[16]);
unsigned hardware_health(uint8_t *out);
RAM void stack_clear_unused(void);
void stack_clear_range(void *base,uintptr_t stack_pointer);
unsigned signature_der(const uint8_t raw[64], uint8_t out[72]);
int storage_load(void);
int storage_probe(void);
int storage_auth_key(uint8_t output[32]);
int storage_commit(void);
int credential_counter(uint32_t *counter);
int storage_reset(void);
RAM int flash_read_safe(unsigned a, void *p, unsigned n);
RAM int flash_erase_safe(unsigned a);
RAM int flash_write_safe(unsigned a, const void *p, unsigned n);
void session_reset(void);
void ctap_reset_session(void);
unsigned ctap_request(const uint8_t *in, unsigned n, uint8_t *out);
unsigned u2f_request(const uint8_t *in, unsigned n, uint8_t *out);
unsigned apdu_request(const uint8_t *in, unsigned n, uint8_t *out);
RAM void usb_init_key(void);
RAM void usb_poll_key(void);
void usb_prepare_suspend(void);
int usb_is_executing(void);
void key_watchdog(unsigned ms);
unsigned update_request(const uint8_t *in, unsigned n, uint8_t *out);
#ifdef HOST_TEST
extern uint8_t owner_public_key[64];
#else
extern const uint8_t owner_public_key[64];
#endif
/* Definite-length CBOR; type 8 represents an unsigned 64-bit scalar without truncation. */
typedef struct { const uint8_t *p, *end; unsigned type, size; const uint8_t *data; } Cbor;
int cbor_read(Cbor *c);
int cbor_skip(Cbor *c, unsigned depth);
int cbor_find(const uint8_t *p, unsigned n, int key, Cbor *v);
int cbor_text_find(const uint8_t *p, unsigned n, const char *key, Cbor *v);
typedef struct { uint8_t *p, *end; int bad; } Writer;
void cb_copy(Writer *w,const void *p,unsigned n);
void cb_head(Writer *w, unsigned type, unsigned n);
void cb_int(Writer *w, int n);
void cb_bytes(Writer *w, const void *p, unsigned n);
void cb_text(Writer *w, const char *p);
void cb_bool(Writer *w, int n);
unsigned tlv_put(uint8_t *p, unsigned tag, const void *v, unsigned n);
int tlv_find(const uint8_t *p, unsigned n, unsigned tag, const uint8_t **v, unsigned *len);

int aes_cbc_key(int enc,const uint8_t *key,unsigned bits,const uint8_t initial_iv[16],const void *in,unsigned n,void *out);
int aes_cbc_iv(int enc,const uint8_t key[32],const uint8_t iv[16],const void *in,unsigned n,void *out);
int credential_used(unsigned slot);
unsigned credential_rp_index(unsigned slot);
int credential_id_matches(unsigned slot,const uint8_t id[64]);
const uint8_t *credential_rp(unsigned slot);
int credential_read(unsigned slot,Credential *out);
int credential_wrap(Credential *c);
int credential_match(unsigned slot,const void *id,unsigned n);
int credential_id_read(const Credential *c,unsigned offset,void *out,unsigned n);
void credential_write_id(Writer *w,const Credential *c);
int credential_save_external(unsigned slot,const Credential *c,const void *id,unsigned n);
int credential_reserved(unsigned slot);
int storage_import_begin(void);
int storage_import_finish(void);
void storage_import_abort(void);
int ccm_bytes(int enc,const uint8_t key[32],const void *nonce,unsigned nn,const void *aad,unsigned an,const void *input,unsigned n,void *output,uint8_t tag[16]);
int credential_save(unsigned slot,const Credential *value);
int credential_delete(unsigned slot);
unsigned credential_count(void);
unsigned credential_remaining(void);
unsigned credential_remaining_worst(void);
int credential_create(Credential *c,uint8_t public_key[96]);
int credential_open(const uint8_t *id,unsigned n,const uint8_t rp[32],Credential *c);
void credential_secrets(Credential *c);
unsigned storage_free_bytes(void);
int storage_credential_state(uint8_t out[16]);
unsigned storage_live_bytes(void);

extern int storage_full;

unsigned utf8_copy(uint8_t *out,unsigned cap,const uint8_t *in,unsigned n);

int ed_public(const uint8_t seed[32],uint8_t q[32]);
int ed_sign(const uint8_t seed[32],const void *message,unsigned n,uint8_t sig[64]);
int credential_public(const Credential *c,uint8_t q[96]);
unsigned credential_sign(const Credential *c,const void *message,unsigned n,uint8_t signature[104]);
unsigned credential_created(unsigned slot);
int cbor_validate(const uint8_t *p,unsigned n);
int operation_commit(void);
int operation_cancelled(void);


int ed_selftest(void);

void ctap_channel(unsigned cid);
void ctap_poll(uint32_t now);


#define LARGE_BLOB_SIZE BLOB_BANK_SIZE
extern unsigned storage_blob_staging;
int storage_blob_reload(void);
int storage_blob_begin(unsigned total);
int storage_blob_write(unsigned offset,const void *p,unsigned n);
int storage_blob_finish(void);
void storage_blob_abort(void);
int storage_blob_read(unsigned offset,void *out,unsigned n);

int user_presence(unsigned timeout_ms);
void presence_status(int waiting);
int device_secret_seal(int encrypt,const uint8_t nonce[16],const uint8_t input[32],uint8_t output[32],uint8_t tag[16]);

int credential_algorithm(const Credential *c);
unsigned credential_public_size(const Credential *c);

int user_presence_hold(unsigned timeout_ms,unsigned hold_ms);

unsigned local_certificate(const uint8_t key[32],const uint8_t public_key[64],uint8_t *output);

void platform_crypto_cleanup(void);
