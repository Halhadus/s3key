/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "smartcard.h"
#include "power.h"
#include "crypto_service.h"
#include "device_roots.h"
#define VAULT_CONFIG 0x04000001u
#define VAULT_RECORD 0x04000100u
#define VAULT_SLOTS 256u
#define VAULT_RECORD_MAX 2048u
typedef struct { uint8_t salt[16],rounds[4],verifier[32],wrapped[60],dek_hash[32],retries; } VaultConfig;
static VaultConfig config;
static uint8_t challenge[32],session[32],ephemeral[32],public_key[32],token[32];
static unsigned token_valid;static uint32_t token_at,token_used;
#define VAULT_IDLE_MS 300000u
#define VAULT_TOKEN_MS 86400000u
static unsigned configured,config_valid,authenticated,challenge_valid,sequence;
static uint32_t owner,used_at;
static uint8_t revision[16];static unsigned revision_valid;
static int revise(void) { revision_valid=random_bytes(revision,sizeof(revision));return revision_valid; }
_Static_assert(MAX_MSG>=VAULT_RECORD_MAX+38,"vault message capacity");
static void clear_challenge(void) { challenge_valid=0;wipe(challenge,32);wipe(ephemeral,32);wipe(public_key,32); }
static void close_channel(void) { wipe(&config,sizeof(config));clear_challenge();wipe(session,32);configured=config_valid=authenticated=challenge_valid=sequence=owner=used_at=0;vault_store_unload(); }
static void revoke_token(void) { token_valid=0;token_at=token_used=0;wipe(token,32); }
void vault_reset(void) { revoke_token();close_channel(); }
static int renew_token(void) { revoke_token();if(!random_bytes(token,32) || crypto_fault) { wipe(token,32);return 0; }token_at=token_used=ticks();token_valid=1;return 1; }
void vault_channel_reset(uint32_t channel) { if(owner==channel) vault_reset(); }
void vault_poll(void) { uint32_t now=ticks();if(token_valid && (now-token_used>=VAULT_IDLE_MS || now-token_at>=VAULT_TOKEN_MS)) vault_reset();else if(owner && now-used_at>=VAULT_IDLE_MS) close_channel(); }
unsigned vault_next_ms(void) { uint32_t now=ticks();unsigned wait=owner?deadline_ms(now,used_at,VAULT_IDLE_MS):UINT32_MAX;if(token_valid) { unsigned idle=deadline_ms(now,token_used,VAULT_IDLE_MS),life=deadline_ms(now,token_at,VAULT_TOKEN_MS);if(idle<wait) wait=idle;if(life<wait) wait=life; }return wait; }
static unsigned reply(uint8_t *out,unsigned n,unsigned status) { if(n) memmove(out+2,out,n);out[0]=status>>8;out[1]=status;return n+2; }
static int valid_config(const VaultConfig *value) { return le32(value->rounds)==600000 && value->retries<=8; }
static int load(void) { unsigned n=0,size=vault_store_size(VAULT_CONFIG);configured=size!=0;config_valid=0;if(!configured || size!=sizeof(config)) return 1;int found=vault_store_get(VAULT_CONFIG,&config,sizeof(config),&n);if(found!=1 || n!=sizeof(config)) return 0;config_valid=valid_config(&config);if(!config_valid) wipe(&config,sizeof(config));return 1; }
static int password_key(const char *label,const uint8_t salt[16],const uint8_t auth[32],uint8_t out[32]) { uint8_t message[68];unsigned n=strlen(label);memcpy(message,label,n);memcpy(message+n,salt,16);memcpy(message+n+16,auth,32);int ok=!crypto_fault && s3_root_hmac(S3_HMAC0,message,n+48,out) && !crypto_fault;wipe(message,sizeof(message));if(!ok) wipe(out,32);return ok; }
static void token_key(const char *label,const uint8_t transport[32],uint8_t out[32]) { uint8_t message[39];unsigned n=strlen(label);memcpy(message,label,n);memcpy(message+n,transport,32);hmac256(token,32,message,n+32,out);wipe(message,sizeof(message)); }
static unsigned info(uint8_t *out) { out[0]=configured;out[1]=configured?(config_valid?config.retries:0):8;out[2]=VAULT_SLOTS>>8;out[3]=VAULT_SLOTS&255;out[4]=VAULT_RECORD_MAX>>8;out[5]=VAULT_RECORD_MAX&255;putle32(out+6,vault_store_ready()?vault_store_available():VAULT_SIZE/2-128);memset(out+10,0,116);for(unsigned i=0;i<VAULT_SLOTS;i++) if(vault_store_size(VAULT_RECORD+i)) out[10+i/8]|=1u<<(i%8);if(config_valid) { memcpy(out+42,config.salt,16);memcpy(out+58,config.rounds,4); }clear_challenge();if(!random_bytes(challenge,32) || !random_bytes(ephemeral,32) || !s3_x25519_public(ephemeral,public_key) || crypto_fault) return 0;challenge_valid=1;memcpy(out+62,public_key,32);memcpy(out+94,challenge,32);return 126; }
/* One ephemeral X25519 exchange per challenge; bind both public keys and the HID channel. */
static int transport_key(uint32_t channel,const uint8_t peer[32],uint8_t key[32]) { uint8_t shared[32],context[100];memcpy(context,challenge,32);memcpy(context+32,public_key,32);memcpy(context+64,peer,32);putbe32(context+96,channel);int ok=challenge_valid && s3_x25519(ephemeral,peer,shared) && s3_hkdf(MBEDTLS_MD_SHA256,context,sizeof(context),shared,32,"S3Key vault transport",21,key,32) && !crypto_fault;clear_challenge();wipe(shared,32);wipe(context,sizeof(context));if(!ok) wipe(key,32);return ok; }
static int unseal(const uint8_t key[32],const char *aad,const uint8_t *data,unsigned n,uint8_t *out) { uint8_t tag[16];memcpy(tag,data+12+n,16);int ok=s3_gcm(0,key,256,data,12,aad,strlen(aad),data+12,n,out,tag) && !crypto_fault;wipe(tag,16);if(!ok) wipe(out,n);return ok; }
static int seal(const uint8_t key[32],const char *aad,const uint8_t *data,unsigned n,uint8_t *out) { int ok=random_bytes(out,12) && s3_gcm(1,key,256,out,12,aad,strlen(aad),data,n,out+12,out+12+n) && !crypto_fault;if(!ok) wipe(out,n+28);return ok; }
static int prepare(VaultConfig *next,const uint8_t data[52],const uint8_t *existing) { uint8_t dek[32],key[32];memcpy(next->salt,data,16);memcpy(next->rounds,data+16,4);next->retries=8;int ok=existing?(memcpy(dek,existing,32),1):random_bytes(dek,32);if(ok) { hash256(dek,32,next->dek_hash);ok=password_key("S3Key vault verifier",next->salt,data+20,next->verifier) && password_key("S3Key vault wrap",next->salt,data+20,key) && seal(key,"data key",dek,32,next->wrapped) && !crypto_fault; }wipe(dek,32);wipe(key,32);return ok; }
static unsigned information(uint8_t *out) { unsigned n=info(out);if(!n) { vault_reset();return reply(out,0,0x6581); }return reply(out,n,0x9000); }
static unsigned start(uint32_t channel,uint8_t *out) { close_channel();if(!vault_store_open() || (vault_store_ready() && !load()) || (!revision_valid && !revise())) { revision_valid=0;vault_reset();return reply(out,0,0x6581); }if(!vault_store_ready()) { configured=config_valid=0;wipe(&config,sizeof(config)); }owner=channel;used_at=ticks();return information(out); }
static unsigned finish(uint8_t *out,unsigned n,unsigned status,const uint8_t counter[4]) { uint8_t message[VAULT_RECORD_MAX+8],tag[32];memmove(out+2,out,n);out[0]=status>>8;out[1]=status;message[0]='R';memcpy(message+1,counter,4);memcpy(message+5,out,n+2);hmac256(session,32,message,n+7,tag);memcpy(out+n+2,tag,32);wipe(message,sizeof(message));wipe(tag,32);if(crypto_fault) { wipe(out,n+34);vault_reset();return reply(out,0,0x6581); }return reply(out,n+34,0x9000); }
unsigned vault_request(uint32_t channel,const uint8_t *in,unsigned size,uint8_t *out) {
    vault_poll();if(!channel || channel==UINT32_MAX) return reply(out,0,0x6982);if(!application_ready || recovery_mode || crypto_fault || !storage_ok) { revision_valid=0;vault_reset();return reply(out,0,0x6985); }
    if(size<2 || size>MAX_MSG) return reply(out,0,0x6700);unsigned op=in[0],slot=in[1],n=size-2;const uint8_t *data=in+2;
    if(!op) return slot || n?reply(out,0,0x6a86):start(channel,out);
    if(owner!=channel) return reply(out,0,0x6982);if(!vault_store_ready() && configured) { revision_valid=0;vault_reset();return reply(out,0,0x6581); }
    if(op==2) { if(slot || n) return reply(out,0,0x6a86);close_channel();return reply(out,0,0x9000); }
    if(op==3) { if(slot || n!=32) return reply(out,0,0x6a86);if(!token_valid) return reply(out,0,0x9000);uint8_t proof[32];hmac256(token,32,"revoke",6,proof);int ok=!crypto_fault && equal(proof,data,32);wipe(proof,32);if(crypto_fault) { vault_reset();return reply(out,0,0x6581); }if(!ok) return reply(out,0,0x6982);revoke_token();authenticated=sequence=0;wipe(session,32);return reply(out,0,0x9000); }
    if(op==4) { if(slot || n!=2 || data[0]!=0xde || data[1]!=0xad) return reply(out,0,0x6a86);if(!user_presence_hold(30000,5000)) return reply(out,0,0x6985);revision_valid=0;revoke_token();if(!vault_store_init() || !vault_store_clear(4)) { vault_reset();return reply(out,0,0x6581); }return start(channel,out); }
    if(op==1) return slot || n?reply(out,0,0x6a86):information(out);
    if(op==0x10) { if(configured || n!=112 || slot || !challenge_valid) return reply(out,0,0x6985);uint8_t key[32],plain[52];VaultConfig next;int ok=transport_key(channel,data,key) && unseal(key,"setup",data+32,sizeof(plain),plain);wipe(key,32);if(!ok || le32(plain+16)!=600000) { wipe(plain,sizeof(plain));return reply(out,0,crypto_fault?0x6581:0x6982); }if(!user_presence(30000)) { wipe(plain,sizeof(plain));return reply(out,0,0x6985); }ok=prepare(&next,plain,0) && vault_store_init() && vault_store_put(VAULT_CONFIG,&next,sizeof(next));wipe(plain,sizeof(plain));if(ok) config=next;wipe(&next,sizeof(next));if(!ok) { vault_reset();return reply(out,0,0x6581); }configured=config_valid=1;if(!revise()) { vault_reset();return reply(out,0,0x6581); }return information(out); }
    if(op==0x11 || op==0x12) {
        uint8_t key[32],candidate[32],expected[32],secret[64];if(!config_valid || !config.retries) return reply(out,0,0x6983);if(slot || n!=92 || !challenge_valid) return reply(out,0,0x6982);authenticated=0;wipe(session,32);int valid=transport_key(channel,data,key) && unseal(key,op==0x11?"unlock":"resume",data+32,32,candidate);
        if(!valid) { wipe(candidate,32);wipe(key,32);if(crypto_fault) { vault_reset();return reply(out,0,0x6581); }return reply(out,0,0x6982); }
        if(op==0x11) { revoke_token();config.retries--;if(!vault_store_patch(VAULT_CONFIG,&config,sizeof(config),offsetof(VaultConfig,retries),1) || !password_key("S3Key vault verifier",config.salt,candidate,expected)) { wipe(candidate,32);wipe(expected,32);wipe(key,32);vault_reset();return reply(out,0,0x6581); }valid=equal(expected,config.verifier,32);wipe(expected,32); }
        else { token_key("resume",key,expected);valid=token_valid && !crypto_fault && equal(candidate,expected,32);wipe(expected,32); }
        if(!valid) { wipe(candidate,32);wipe(key,32);if(crypto_fault) { vault_reset();return reply(out,0,0x6581); }return reply(out,0,op==0x11?0x63c0|config.retries:0x6982); }
        if(op==0x11) { int ok=password_key("S3Key vault wrap",config.salt,candidate,expected) && unseal(expected,"data key",config.wrapped,32,secret);wipe(candidate,32);wipe(expected,32);if(!ok) { wipe(secret,sizeof(secret));wipe(key,32);vault_reset();return reply(out,0,0x6581); }config.retries=8;if(!vault_store_patch(VAULT_CONFIG,&config,sizeof(config),offsetof(VaultConfig,retries),1) || !renew_token()) { wipe(secret,sizeof(secret));wipe(key,32);vault_reset();return reply(out,0,0x6581); } }
        else wipe(candidate,32);
        unsigned length=0;int ok=1;if(op==0x11) { hmac256(key,32,"session",7,session);memcpy(secret+32,token,32);hmac256(key,32,"keys",4,expected);ok=seal(expected,"keys",secret,sizeof(secret),out);length=92;wipe(secret,sizeof(secret));wipe(expected,32); }else { token_key("session",key,session);token_key("resumed",key,out);length=32; }wipe(key,32);if(!ok || crypto_fault) { wipe(out,length);vault_reset();return reply(out,0,0x6581); }authenticated=1;sequence=1;token_used=used_at=ticks();return reply(out,length,0x9000);
    }
    if(!authenticated || n<36 || n>VAULT_RECORD_MAX+36 || le32(data)!=sequence || !sequence) { authenticated=0;wipe(session,32);return reply(out,0,0x6982); }
    uint8_t message[VAULT_RECORD_MAX+6],tag[32];n-=36;message[0]=op;message[1]=slot;memcpy(message+2,data,n+4);hmac256(session,32,message,n+6,tag);int ok=!crypto_fault && equal(tag,data+n+4,32);wipe(message,sizeof(message));wipe(tag,32);if(!ok) { authenticated=0;wipe(session,32);return reply(out,0,0x6982); }sequence++;token_used=used_at=ticks();unsigned z=0,status=0x9000;const uint8_t *value=data+4;
    if((op==0x20 || op==0x25) && !n) { int found=vault_store_get(VAULT_RECORD+slot,out,VAULT_RECORD_MAX,&z);if(found<=0) status=found<0?0x6581:0x6a88;else if(op==0x25) { unsigned metadata=z>=2?((unsigned)out[0]<<8)|out[1]:0;if(metadata<28 || metadata+30>z) { wipe(out,z);z=0;status=0x6a80; }else { memmove(out,out+2,metadata);wipe(out+metadata,z-metadata);z=metadata; } } }
    else if(op==0x21 && n>=58 && n<=VAULT_RECORD_MAX && (((unsigned)value[0]<<8)|value[1])>=28 && (((unsigned)value[0]<<8)|value[1])+30<=n) { if(!vault_store_put(VAULT_RECORD+slot,value,n)) status=0x6581; }
    else if(op==0x22 && !n) { if(!vault_store_delete(VAULT_RECORD+slot)) status=0x6581; }
    else if(op==0x23 && !slot && n==112) { uint8_t plain[84],key[32];VaultConfig next;hmac256(session,32,"change",6,key);int valid=unseal(key,"change",value,sizeof(plain),plain);wipe(key,32);if(valid) { hash256(plain+52,32,key);valid=!crypto_fault && equal(key,config.dek_hash,32);wipe(key,32); }if(!valid || le32(plain+16)!=600000) status=crypto_fault?0x6581:0x6a80;else if(!user_presence(30000)) status=0x6985;else if(!prepare(&next,plain,plain+52) || !vault_store_put(VAULT_CONFIG,&next,sizeof(next))) status=0x6581;else { config=next;hmac256(session,32,"token",5,key);if(renew_token() && seal(key,"token",token,32,out)) z=60;else status=0x6581;wipe(key,32); }wipe(plain,sizeof(plain));wipe(&next,sizeof(next)); }
    else if(op==0x26 && !slot && !n) { memcpy(out,revision,sizeof(revision));z=sizeof(revision); }
    else status=0x6a86;
    if(status==0x9000 && (op==0x21 || op==0x22 || op==0x23) && !revise()) status=0x6581;
    unsigned result=finish(out,z,status,data);if(status==0x6581 || !vault_store_ready()) { revision_valid=0;vault_reset(); }return result;
}
unsigned vault_security_state(void) { VaultConfig value;unsigned n=0,size=vault_store_size(VAULT_CONFIG);if(!size) return 1;if(size!=sizeof(value)) return 0;int found=vault_store_get(VAULT_CONFIG,&value,sizeof(value),&n);unsigned result=found==1 && n==sizeof(value) && valid_config(&value)?2:0;wipe(&value,sizeof(value));return result; }
