/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "authenticator.h"
#include "vault.h"
#define CARD_MAX 8192u
#define CARD_OBJECT_MAX 8192u
#define CARD_OBJECT_COUNT 192u
#define CARD_KEY_RSA 1u
#define CARD_KEY_EC 2u
#define CARD_KEY_ED25519 3u
#define CARD_KEY_X25519 4u
#define CARD_KEY_RSA_DS 5u
typedef struct { unsigned cla,ins,p1,p2,n,le;const uint8_t *data; } CardCommand;
typedef struct { uint16_t kind,bits;uint8_t curve,pin_policy,touch_policy,origin;uint16_t secret_len,public_len;uint8_t secret[1604],public_key[520]; } CardKey;
typedef struct { uint8_t salt[16],hash[32],length,retries,limit,state; } CardPin;
int object_flash_read(unsigned offset,void *out,unsigned n);
int object_flash_write(unsigned offset,const void *in,unsigned n);
int object_flash_erase(unsigned offset);
int application_secret_seal(int encrypt,const uint8_t nonce[16],const uint8_t input[32],uint8_t output[32],uint8_t tag[16]);
int objects_init(void);
int objects_ready(void);
int objects_probe(void);
int objects_inspect(void);
void objects_unload(void);
int object_get(uint32_t id,void *out,unsigned capacity,unsigned *size);
typedef struct { uint32_t id;const void *value;unsigned size; } ObjectChange;
int object_patch(uint32_t id,const void *value,unsigned size,unsigned start,unsigned length);
int object_put(uint32_t id,const void *value,unsigned size);
int object_update(const ObjectChange *changes,unsigned count);
int object_delete(uint32_t id);
int object_clear(unsigned application);
unsigned object_available(void);
int card_parse(const uint8_t *in,unsigned n,CardCommand *c);
unsigned card_status(uint8_t *out,unsigned sw);
int card_tlv_next(const uint8_t **p,unsigned *n,unsigned *tag,const uint8_t **value,unsigned *size);
int card_find(const void *p,unsigned n,unsigned tag,const uint8_t **value,unsigned *size);
unsigned card_tlv(uint8_t *out,unsigned tag,const void *value,unsigned size);
int card_pin_set(CardPin *pin,const uint8_t *value,unsigned n,unsigned minimum,unsigned limit);
unsigned application_security_state(void);
unsigned card_pin_state(uint32_t id,unsigned default_length);
unsigned openpgp_security_state(void);
unsigned piv_security_state(void);
unsigned oath_security_state(void);
unsigned vault_security_state(void);
int card_pin_match(const CardPin *pin,const uint8_t *value,unsigned n);
int card_pin_verify(uint32_t object,CardPin *pin,const uint8_t *value,unsigned n);
static inline int card_key_is_rsa(const CardKey *key) { return key->kind==CARD_KEY_RSA || key->kind==CARD_KEY_RSA_DS; }
int card_key_import_ds(CardKey *key,const void *data,unsigned size);
int card_ds_private(const CardKey *key,const uint8_t *input,uint8_t *output);
int card_key_generate(CardKey *key,unsigned kind,unsigned parameter);
int card_key_import_rsa(CardKey *key,unsigned bits,const uint8_t *exponent,unsigned en,const uint8_t *p,unsigned pn,const uint8_t *q,unsigned qn);
int card_key_import_ec(CardKey *key,unsigned kind,unsigned curve,const uint8_t *secret,unsigned n);
int card_key_load(uint32_t id,CardKey *key);
int card_key_save(uint32_t id,const CardKey *key);
unsigned card_key_public(const CardKey *key,uint8_t *out,int pgp);
unsigned card_key_sign(const CardKey *key,const uint8_t *data,unsigned n,uint8_t *out,int encoded);
unsigned card_key_decipher(const CardKey *key,const uint8_t *data,unsigned n,uint8_t *out);
unsigned card_key_agree(const CardKey *key,const uint8_t *data,unsigned n,uint8_t *out);
unsigned card_certificate(const CardKey *subject,const CardKey *issuer,uint8_t *out);
void smartcard_reset(void);
unsigned smartcard_request(const uint8_t *in,unsigned n,uint8_t *out);
unsigned openpgp_select(uint8_t *out);
unsigned openpgp_command(const CardCommand *c,uint8_t *out);
void openpgp_reset(void);
unsigned piv_select(uint8_t *out);
unsigned piv_command(const CardCommand *c,uint8_t *out);
void piv_reset(void);
unsigned oath_select(uint8_t *out);
unsigned oath_command(const CardCommand *c,uint8_t *out);
void oath_reset(void);

unsigned object_size(uint32_t id);
int vault_flash_read(unsigned offset,void *out,unsigned n);
int vault_flash_write(unsigned offset,const void *in,unsigned n);
int vault_flash_erase(unsigned offset);
int vault_secret_seal(int enc,const uint8_t nonce[16],const uint8_t input[32],uint8_t out[32],uint8_t tag[16]);
void vault_store_unload(void);
int vault_store_init(void);
int vault_store_probe(void);
int vault_store_inspect(void);
int vault_store_open(void);
int vault_store_ready(void);
unsigned vault_store_available(void);
unsigned vault_store_size(uint32_t id);
int vault_store_get(uint32_t id,void *out,unsigned capacity,unsigned *size);
int vault_store_patch(uint32_t id,const void *value,unsigned size,unsigned start,unsigned length);
int vault_store_put(uint32_t id,const void *value,unsigned size);
int vault_store_delete(uint32_t id);
int vault_store_clear(unsigned app);
int vault_store_update(const ObjectChange *changes,unsigned count);
