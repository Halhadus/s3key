/* SPDX-License-Identifier: GPL-3.0-or-later. Bounded Flash journal with sector copy/commit/retire GC. */
#include "authenticator.h"
#include "tinycrypt/hmac_prng.h"
#include "tinycrypt/hmac.h"
#include "mbedtls/sha256.h"
#define SECTOR_HEADER 32u
#define RECORD_HEADER 32u
#define KEY_CONFIG (2*FIDO_SLOTS)
#define KEY_BLOB (KEY_CONFIG+1)
#define KEY_IMPORT (KEY_BLOB+1)
#define KEY_GENERATION (KEY_IMPORT+1)
#define KEY_HOT (KEY_GENERATION+1)
#define KEY_COUNT (KEY_HOT+1)
#define MAX_RECORD 1536u
#define CORE_SIZE 440u
#define MAX_CREDENTIAL_PAYLOAD (74u+4u*64u+2u+1023u+112u+1u+64u)
#define RECORD_SPACE(n) (((RECORD_HEADER+(n)+15u)&~15u)+16u)
/* A sector with fewer than six units (credential=3, RP/metadata=1) fits
 * a maximum credential. Reserve one such sector and one GC spare. */
_Static_assert(MAX_CREDENTIAL_PAYLOAD<=MAX_RECORD && 2*RECORD_SPACE(MAX_CREDENTIAL_PAYLOAD)+RECORD_SPACE(319)+RECORD_SPACE(CORE_SIZE)<=4096-SECTOR_HEADER,"credential GC packing bound");
_Static_assert(STORE_SECTORS>=(4*FIDO_SLOTS+5)/6+2,"credential GC capacity");
#define NO_KEY 0xffffffffu
#define RP_KEY(i) (FIDO_SLOTS+(i))
typedef struct { uint32_t address,sequence;uint16_t length;uint8_t kind,pad; } Index;
typedef struct { uint32_t epoch,replaces;uint16_t end;uint8_t valid; } Sector;
static Index index_table[KEY_COUNT];
static Sector sectors[STORE_SECTORS];
static uint8_t rp_cache[2][32];static uint16_t rp_refs[FIDO_SLOTS];static unsigned rp_cache_id[2]={NO_KEY,NO_KEY},rp_cache_next;
unsigned storage_blob_staging;static unsigned blob_bank=NO_KEY;
static unsigned sequence,epoch,active_sector,pending_rp=NO_KEY;
static uint32_t counter_next,counter_limit;
static unsigned import_active,import_first,committed_first,committed_last;
static uint8_t auth_key[32];
AuthenticatorState state;
int storage_ok,storage_full;

static unsigned base(unsigned sector) { return STORE_BASE+4096*sector; }
static unsigned record_size(unsigned n) { return RECORD_SPACE(n); }
static int tag_begin(struct tc_hmac_state_struct *mac,const uint8_t h[16]) { return tc_hmac_set_key(mac,auth_key,32) && tc_hmac_init(mac) && tc_hmac_update(mac,h,16); }
static int tag_end(struct tc_hmac_state_struct *mac,uint8_t tag[16]) { uint8_t full[32];int ok=tc_hmac_final(full,32,mac) && !crypto_fault;if(ok) memcpy(tag,full,16);wipe(full,sizeof(full));wipe(mac,sizeof(*mac));return ok; }
static int header_tag(const uint8_t h[16],uint8_t tag[16]) { struct tc_hmac_state_struct mac;int ok=tag_begin(&mac,h) && tag_end(&mac,tag);wipe(&mac,sizeof(mac));return ok; }
static int all_ff(const uint8_t *p,unsigned n) { for(unsigned i=0;i<n;i++) if(p[i]!=255) return 0;return 1; }
static int erased(unsigned address,unsigned n) { uint8_t b[1024];for(unsigned i=0;i<n;i+=sizeof(b)) { unsigned z=n-i;if(z>sizeof(b)) z=sizeof(b);if(!flash_read_safe(address+i,b,z) || !all_ff(b,z)) return 0;platform_poll(); }return 1; }
static int fail(void) { storage_ok=0;wipe(auth_key,sizeof(auth_key));return 0; }
static int record_published(unsigned address,const uint8_t h[16]) { uint8_t marker[16];if(!flash_read_safe(address+16,marker,16)) return -1;for(unsigned i=0;i<16;i++) if(marker[i]!=(uint8_t)~h[i]) return 0;return 1; }
static int read_record(unsigned address,uint8_t h[16]) {
    if(!flash_read_safe(address,h,16) || !equal(h,"HDR3",4) || record_published(address,h)!=1) return 0;unsigned n=h[4]|((unsigned)h[5]<<8),key=h[6]|((unsigned)(h[7]>>3)<<8);if(n>MAX_RECORD || key>=KEY_COUNT || (h[7]&7)>4 || !le32(h+8) || record_size(n)>4096-(address&4095)) return 0;
    uint8_t b[64],tag[16],actual[16];struct tc_hmac_state_struct mac;int ok=tag_begin(&mac,h);uint32_t crc=crc32_update(0xffffffff,h+4,8);for(unsigned o=0;ok && o<n;o+=64) { unsigned z=n-o;if(z>64) z=64;ok=flash_read_safe(address+32+o,b,z);if(ok) { crc=crc32_update(crc,b,z);ok=tc_hmac_update(&mac,b,z); } }if(ok) ok=tag_end(&mac,tag) && flash_read_safe(address+record_size(n)-16,actual,16) && equal(tag,actual,16);wipe(&mac,sizeof(mac));wipe(b,sizeof(b));wipe(tag,16);wipe(actual,16);return ok && crc==le32(h+12);
}
/* kind: 0 metadata, 1 credential/RP, 2 tombstone, 3 staged import,
 * 4 normalized import already covered by the durable import generation floor. */
static int write_record(unsigned address,unsigned key,unsigned kind,unsigned seq,const void *payload,unsigned n) {
    uint8_t h[16];memset(h,255,16);h[4]=n;h[5]=n>>8;h[6]=key;h[7]=kind|((key>>8)<<3);putle32(h+8,seq);uint32_t crc=crc32_update(0xffffffff,h+4,8);crc=crc32_update(crc,payload,n);putle32(h+12,crc);
    memcpy(h,"HDR3",4);uint8_t marker[16],tag[16];struct tc_hmac_state_struct mac;int ok=tag_begin(&mac,h) && (!n || tc_hmac_update(&mac,payload,n)) && tag_end(&mac,tag);wipe(&mac,sizeof(mac));for(unsigned i=0;i<16;i++) marker[i]=~h[i];ok=ok && (!n || flash_write_safe(address+32,payload,n)) && flash_write_safe(address+record_size(n)-16,tag,16) && flash_write_safe(address,h,16) && flash_write_safe(address+16,marker,16);wipe(tag,sizeof(tag));return ok && read_record(address,h);
}
static void use_record(unsigned key,unsigned kind,unsigned seq,unsigned address,unsigned n) { index_table[key].address=address;index_table[key].sequence=seq;index_table[key].length=n;index_table[key].kind=kind;if(seq>sequence) sequence=seq; }
static int checked(unsigned key) { Index *e=&index_table[key];uint8_t h[16];if(!e->address || !read_record(e->address,h) || e->length!=(unsigned)(h[4]|h[5]<<8) || key!=(unsigned)(h[6]|(h[7]>>3)<<8) || e->sequence!=le32(h+8) || e->kind!=(h[7]&7)) return fail();platform_poll();return 1; }
static int begin_sector(unsigned s,unsigned replaces) {
    if(epoch==0xffffffffu || !flash_erase_safe(base(s)) || !erased(base(s),4096)) return 0;uint8_t h[32];memcpy(h,"SEC3",4);putle32(h+4,++epoch);putle32(h+8,replaces);putle32(h+12,0);
    if(!header_tag(h,h+16) || !flash_write_safe(base(s)+16,h+16,16)) return 0;sectors[s].epoch=epoch;sectors[s].replaces=replaces;sectors[s].end=SECTOR_HEADER;sectors[s].valid=0;return 1;
}
static int commit_sector(unsigned s) { uint8_t prefix[16],tag[16],h[32];memcpy(prefix,"SEC3",4);putle32(prefix+4,sectors[s].epoch);putle32(prefix+8,sectors[s].replaces);putle32(prefix+12,0);if(!flash_write_safe(base(s),prefix,16) || !flash_read_safe(base(s),h,32) || !equal(prefix,h,16) || !header_tag(h,tag) || !equal(tag,h+16,16)) return 0;sectors[s].valid=1;return 1; }
static int live_key(unsigned key) { return index_table[key].address && (key<FIDO_SLOTS || key>=2*FIDO_SLOTS || rp_refs[key-FIDO_SLOTS] || pending_rp==key-FIDO_SLOTS); }
static unsigned sector_live(unsigned s,unsigned exclude) { unsigned total=0;for(unsigned k=0;k<KEY_COUNT;k++) if(k!=exclude && live_key(k) && (index_table[k].address&~4095u)==base(s)) total+=record_size(index_table[k].length);return total; }
unsigned storage_live_bytes(void) { unsigned n=0;for(unsigned k=0;k<KEY_COUNT;k++) if(live_key(k)) n+=record_size(index_table[k].length);return n; }
unsigned storage_free_bytes(void) { unsigned cap=(STORE_SECTORS-1)*(4096-SECTOR_HEADER),used=storage_live_bytes();return used<cap?cap-used:0; }
/* Copy latest records and replacement into an uncommitted spare; publish the
 * sector only when every record is complete. Its header supersedes source epoch
 * even if power loss interrupts the following source erase. */
static int collect(unsigned spare,unsigned source,unsigned key,unsigned kind,const void *payload,unsigned n) {
    if(!begin_sector(spare,sectors[source].epoch)) return fail();uint8_t buffer[MAX_RECORD];unsigned pos=SECTOR_HEADER;
    for(unsigned k=0;k<KEY_COUNT;k++) if(k!=key && live_key(k) && (index_table[k].address&~4095u)==base(source)) {
        Index old=index_table[k];uint8_t h[16];if(!read_record(old.address,h) || !flash_read_safe(old.address+32,buffer,old.length) || !write_record(base(spare)+pos,k,old.kind,old.sequence,buffer,old.length)) { wipe(buffer,sizeof(buffer));return fail(); }pos+=record_size(old.length);platform_poll();
    }
    unsigned new_seq=sequence+1;if((key!=NO_KEY && !write_record(base(spare)+pos,key,kind,new_seq,payload,n)) || !commit_sector(spare)) { wipe(buffer,sizeof(buffer));return fail(); }
    /* Publish RAM indices only after the sector's atomic commit. */
    unsigned at=SECTOR_HEADER;while(at<pos) { uint8_t h[16];if(!read_record(base(spare)+at,h)) return fail();unsigned z=h[4]|((unsigned)h[5]<<8);use_record(h[6]|((unsigned)(h[7]>>3)<<8),h[7]&7,le32(h+8),base(spare)+at,z);at+=record_size(z); }
    if(key!=NO_KEY) use_record(key,kind,new_seq,base(spare)+pos,n);
    for(unsigned k=0;k<KEY_COUNT;k++) if(index_table[k].address && (index_table[k].address&~4095u)==base(source)) { memset(&index_table[k],0,sizeof(Index));if(k>=FIDO_SLOTS && k<2*FIDO_SLOTS) rp_cache_id[0]=rp_cache_id[1]=NO_KEY; }
    sectors[spare].end=pos+(key!=NO_KEY?record_size(n):0);active_sector=spare;sectors[source].valid=0;wipe(buffer,sizeof(buffer));if(!flash_erase_safe(base(source)) || !erased(base(source),4096)) return fail();return 1;
}
static int append(unsigned key,unsigned kind,const void *payload,unsigned n) {
    storage_full=0;if(!storage_ok || crypto_fault || sequence==0xffffffffu || key>=KEY_COUNT || n>MAX_RECORD) return 0;if(!operation_commit()) return 0;unsigned need=record_size(n);
    if(sectors[active_sector].valid && need<=4096u-sectors[active_sector].end) { unsigned at=base(active_sector)+sectors[active_sector].end;if(!write_record(at,key,kind,sequence+1,payload,n)) return fail();use_record(key,kind,sequence+1,at,n);sectors[active_sector].end+=need;return 1; }
    unsigned free_count=0,spare=NO_KEY;for(unsigned i=0;i<STORE_SECTORS;i++) if(!sectors[i].valid) { free_count++;spare=i; }
    if(!free_count) return fail();
    if(free_count>1) { if(!begin_sector(spare,NO_KEY) || !write_record(base(spare)+SECTOR_HEADER,key,kind,sequence+1,payload,n) || !commit_sector(spare)) return fail();use_record(key,kind,sequence+1,base(spare)+SECTOR_HEADER,n);sectors[spare].end=SECTOR_HEADER+need;active_sector=spare;return 1; }
    /* Periodically move the oldest sector even when it contains cold records.
     * This bounds concentration of repeated PIN/counter writes in two sectors. */
    if(!(epoch&15u)) { unsigned oldest=NO_KEY;for(unsigned i=0;i<STORE_SECTORS;i++) if(sectors[i].valid && (oldest==NO_KEY || sectors[i].epoch<sectors[oldest].epoch)) oldest=i;
        if(oldest!=NO_KEY) { if(!collect(spare,oldest,NO_KEY,0,0,0)) return 0;spare=oldest;if(need<=4096u-sectors[active_sector].end) { unsigned at=base(active_sector)+sectors[active_sector].end;if(!write_record(at,key,kind,sequence+1,payload,n)) return fail();use_record(key,kind,sequence+1,at,n);sectors[active_sector].end+=need;return 1; } }
    }
    unsigned source=NO_KEY,best=4097;for(unsigned step=1;step<=STORE_SECTORS;step++) { unsigned i=(active_sector+step)%STORE_SECTORS;if(!sectors[i].valid) continue;unsigned bytes=sector_live(i,key);if(bytes+need<=4096-SECTOR_HEADER && bytes<best) { best=bytes;source=i; } }
    if(source==NO_KEY) { storage_full=1;return 0; }return collect(spare,source,key,kind,payload,n);
}
static int core_valid(void) { return state.fido_pin_set<=1 && state.fido_retries<=8 && state.always_uv<=1 && state.min_pin>=4 && state.min_pin<=63 && state.pin_len<=63 && state.force_change<=1 && state.metadata_protocol>=1 && state.metadata_protocol<=2 && state.pin_complexity<=1 && state.exportable<=1 && state.min_rp_count<=8 && state.large_len<=LARGE_BLOB_SIZE; }
typedef char core_layout_check[(offsetof(AuthenticatorState,min_rp_count)==286 && offsetof(AuthenticatorState,sign_counter)==288 && offsetof(AuthenticatorState,master_key)==292 && offsetof(AuthenticatorState,persistent_tokens)==324 && offsetof(AuthenticatorState,device_id)==388 && offsetof(AuthenticatorState,store_state)==404 && offsetof(AuthenticatorState,pin_complexity)==420)?1:-1];
static int core_encode(uint8_t b[CORE_SIZE]) { memcpy(b,&state,287);b[287]=state.pin_complexity|((state.metadata_protocol-1)<<1)|(state.exportable<<2);putle32(b+288,state.sign_counter);memcpy(b+292,state.master_key,128);putle32(b+436,0);return device_secret_seal(1,state.device_id,state.master_key,b+292,b+420); }
static int core_decode(void) {
    uint8_t b[CORE_SIZE];if(index_table[KEY_CONFIG].kind || index_table[KEY_CONFIG].length!=CORE_SIZE || !flash_read_safe(index_table[KEY_CONFIG].address+32,b,CORE_SIZE) || b[287]>7) return 0;
    memcpy(&state,b,287);state.pin_complexity=b[287]&1;state.metadata_protocol=1+((b[287]>>1)&1);state.exportable=(b[287]>>2)&1;state.sign_counter=le32(b+288);memcpy(state.master_key,b+292,128);int ok=device_secret_seal(0,state.device_id,b+292,state.master_key,b+420);wipe(b,sizeof(b));return ok;
}
static int hot_decode(void) { Index *e=&index_table[KEY_HOT];if(!e->address || e->sequence<index_table[KEY_CONFIG].sequence) return 1;uint8_t b[12];if(e->kind || e->length!=sizeof(b) || !flash_read_safe(e->address+32,b,sizeof(b)) || le32(b)!=index_table[KEY_CONFIG].sequence || b[8]>8 || b[9] || b[10] || b[11] || le32(b+4)<state.sign_counter) return 0;state.sign_counter=le32(b+4);state.fido_retries=b[8];return 1; }
int storage_hot_commit(void) { if(!storage_ok || crypto_fault || !core_valid() || !index_table[KEY_CONFIG].address) return 0;uint8_t b[12]={0};putle32(b,index_table[KEY_CONFIG].sequence);putle32(b+4,state.sign_counter);b[8]=state.fido_retries;return append(KEY_HOT,0,b,sizeof(b))?1:fail(); }
static void empty_blob(void) { state.large_len=17; }
static int defaults(void) { wipe(&state,sizeof(state));state.fido_retries=8;state.min_pin=4;state.metadata_protocol=2;empty_blob();return random_bytes(state.serial,8) && random_bytes(state.master_key,32) && random_bytes(state.persistent_tokens,64) && random_bytes(state.device_id,16) && random_bytes(state.store_state,16); }
static int same_payload(unsigned key,const void *data,unsigned n) { Index *e=&index_table[key];if(!e->address || e->length!=n) return 0;uint8_t b[64];const uint8_t *v=data;for(unsigned i=0;i<n;i+=64) { unsigned z=n-i;if(z>64) z=64;if(!flash_read_safe(e->address+32+i,b,z) || !equal(b,v+i,z)) return 0; }return 1; }
int storage_blob_read(unsigned offset,void *out,unsigned n) { return blob_bank<2 && offset<=state.large_len && n<=state.large_len-offset && flash_read_safe(BLOB_BASE+blob_bank*BLOB_BANK_SIZE+offset,out,n); }
static unsigned blob_target,blob_total,blob_written;
static uint8_t *blob_staging;
static uint8_t import_blob[40];
static int blob_hash(unsigned bank,unsigned n,uint8_t out[32]) { mbedtls_sha256_context h;uint8_t part[128];mbedtls_sha256_init(&h);int ok=!mbedtls_sha256_starts_ret(&h,0);for(unsigned at=0;ok && at<n;at+=sizeof(part)) { unsigned z=n-at;if(z>sizeof(part)) z=sizeof(part);ok=flash_read_safe(BLOB_BASE+bank*BLOB_BANK_SIZE+at,part,z) && !mbedtls_sha256_update_ret(&h,part,z);platform_poll(); }if(ok) ok=!mbedtls_sha256_finish_ret(&h,out);mbedtls_sha256_free(&h);wipe(part,sizeof(part));return ok; }
void storage_blob_abort(void) { if(blob_staging) wipe(blob_staging,BLOB_BANK_SIZE);blob_staging=0;storage_blob_staging=blob_total=blob_written=0; }
int storage_blob_begin(unsigned total) { storage_blob_abort();if(!storage_ok || total<17 || total>LARGE_BLOB_SIZE) return 0;blob_staging=platform_blob_buffer();if(!blob_staging) return 0;blob_target=blob_bank==0?1:0;blob_total=total;storage_blob_staging=1;return 1; }
int storage_blob_write(unsigned offset,const void *p,unsigned n) { if(!storage_blob_staging || offset!=blob_written || n>blob_total-offset) return 0;memcpy(blob_staging+offset,p,n);blob_written+=n;return 1; }
int storage_blob_finish(void) { uint8_t h[32],current[32],m[40];unsigned target=blob_target;int ok=0,same=0;if(!storage_ok || crypto_fault || !storage_blob_staging || blob_written!=blob_total) goto done;hash256(blob_staging,blob_total-16,h);if(crypto_fault || !equal(h,blob_staging+blob_total-16,16)) goto done;hash256(blob_staging,blob_total,h);if(crypto_fault) goto done;if(blob_bank<2 && blob_total==state.large_len) { if(!blob_hash(blob_bank,blob_total,current)) goto done;same=equal(h,current,32); }if(!operation_commit()) goto done;if(same) target=blob_bank;else { for(unsigned at=0;at<BLOB_BANK_SIZE;at+=4096) if(!flash_erase_safe(BLOB_BASE+target*BLOB_BANK_SIZE+at)) goto done;if(!flash_write_safe(BLOB_BASE+target*BLOB_BANK_SIZE,blob_staging,blob_total) || !blob_hash(target,blob_total,current) || !equal(h,current,32)) goto done; }putle32(m,target);putle32(m+4,blob_total);memcpy(m+8,h,32);if(import_active) { memcpy(import_blob,m,40);ok=1; }else ok=same || append(KEY_BLOB,0,m,40);if(ok && !import_active) { blob_bank=target;state.large_len=blob_total; }
done: storage_blob_abort();wipe(h,sizeof(h));wipe(current,sizeof(current));wipe(m,sizeof(m));return ok; }
int storage_blob_reload(void) { Index *e=&index_table[KEY_BLOB];uint8_t m[40],h[32];int pending=index_table[KEY_IMPORT].address && index_table[KEY_IMPORT].length==48 && index_table[KEY_IMPORT].sequence>e->sequence;if(pending) { if(!flash_read_safe(index_table[KEY_IMPORT].address+40,m,40)) return 0;pending=le32(m+4)!=0; }if(!pending && !e->address) { empty_blob();return 1; }if((!pending && (e->kind || e->length!=40 || !flash_read_safe(e->address+32,m,40))) || le32(m)>1 || le32(m+4)<17 || le32(m+4)>LARGE_BLOB_SIZE) return 0;blob_bank=le32(m);state.large_len=le32(m+4);int ok=blob_hash(blob_bank,state.large_len,h) && equal(h,m+8,32);wipe(h,32);wipe(m,40);return ok; }
int storage_commit(void) { if(!storage_ok || crypto_fault || !core_valid()) return 0;uint8_t b[CORE_SIZE];if(!core_encode(b)) { wipe(b,sizeof(b));return fail(); }if(!same_payload(KEY_CONFIG,b,CORE_SIZE)) { if(!append(KEY_CONFIG,0,b,CORE_SIZE)) { wipe(b,sizeof(b));return fail(); } }else if(index_table[KEY_HOT].address && index_table[KEY_HOT].sequence>index_table[KEY_CONFIG].sequence) { uint8_t hot[12]={0};putle32(hot,index_table[KEY_CONFIG].sequence);putle32(hot+4,state.sign_counter);hot[8]=state.fido_retries;if(!same_payload(KEY_HOT,hot,sizeof(hot)) && !storage_hot_commit()) { wipe(b,sizeof(b));return fail(); } }wipe(b,sizeof(b));if(blob_bank<2 || storage_blob_staging) return 1;uint8_t initial[17]={0x80},h[32];hash256(initial,1,h);memcpy(initial+1,h,16);int ok=storage_blob_begin(17) && storage_blob_write(0,initial,17) && storage_blob_finish();wipe(initial,17);wipe(h,32);return ok; }
static const uint8_t *rp_hash(unsigned id) {
    for(unsigned i=0;i<2;i++) if(rp_cache_id[i]==id) { rp_cache_next=i^1;return rp_cache[i]; }
    if(id>=FIDO_SLOTS) { storage_ok=0;return rp_cache[0]; }unsigned i=rp_cache_next;rp_cache_next^=1;uint8_t p[319];Index *r=&index_table[RP_KEY(id)];wipe(rp_cache[i],32);rp_cache_id[i]=NO_KEY;
    if(id>=FIDO_SLOTS || !r->address || r->kind!=1 || r->length<3 || r->length>319 || !checked(RP_KEY(id)) || !flash_read_safe(r->address+32,p,r->length) || !p[0] || p[0]>253 || p[1]>64 || r->length!=2u+p[0]+p[1]) { storage_ok=0;return rp_cache[i]; }
    hash256(p+2,p[0],rp_cache[i]);rp_cache_id[i]=id;wipe(p,sizeof(p));platform_poll();return rp_cache[i];
}
static int refs(void) { memset(rp_refs,0,sizeof(rp_refs));for(unsigned i=0;i<FIDO_SLOTS;i++) if(credential_reserved(i)) { uint8_t rpbytes[74];if(!flash_read_safe(index_table[i].address+32,rpbytes,74)) return 0;unsigned rp=rpbytes[64]|((unsigned)rpbytes[73]<<8);if(rp>=FIDO_SLOTS || !index_table[RP_KEY(rp)].address || index_table[RP_KEY(rp)].kind!=1) return 0;rp_refs[rp]++; }return 1; }
static int load_storage(int writable,int reload) {
    uint32_t saved_next=counter_next,saved_limit=counter_limit;uint8_t saved_id[16];memcpy(saved_id,state.device_id,sizeof(saved_id));unsigned preserve=reload && writable && storage_ok && saved_next<=saved_limit;
    storage_blob_abort();import_active=committed_first=committed_last=0;wipe(&state,sizeof(state));memset(index_table,0,sizeof(index_table));memset(sectors,0,sizeof(sectors));rp_cache_id[0]=rp_cache_id[1]=NO_KEY;rp_cache_next=storage_blob_staging=0;blob_bank=NO_KEY;memset(rp_refs,0,sizeof(rp_refs));sequence=epoch=active_sector=0;counter_next=counter_limit=0;pending_rp=NO_KEY;storage_ok=storage_full=0;
    wipe(auth_key,sizeof(auth_key));if(!storage_auth_key(auth_key)) return fail();unsigned valid=0;for(unsigned i=0;i<STORE_SECTORS;i++) { uint8_t h[32],tag[16];if(!flash_read_safe(base(i),h,32)) return fail();int current=equal(h,"SEC3",4);if(current && (!header_tag(h,tag) || !equal(tag,h+16,16))) return fail();if(current && le32(h+4)) { sectors[i].valid=1;sectors[i].epoch=le32(h+4);sectors[i].replaces=le32(h+8);if(sectors[i].epoch>epoch) epoch=sectors[i].epoch;valid++; } }
    for(unsigned i=0;i<STORE_SECTORS;i++) if(sectors[i].valid) for(unsigned j=0;j<STORE_SECTORS;j++) if(i!=j && sectors[j].valid && sectors[j].replaces==sectors[i].epoch) { sectors[i].valid=0;break; }
    unsigned newest=0;for(unsigned i=0;i<STORE_SECTORS;i++) if(sectors[i].valid) {
        unsigned pos=SECTOR_HEADER;while(pos+RECORD_HEADER<=4096) { uint8_t h[16];if(!flash_read_safe(base(i)+pos,h,16)) return 0;if(all_ff(h,16)) { if(!erased(base(i)+pos,4096-pos)) pos=4096;break; }int published=record_published(base(i)+pos,h);if(published<0) return 0;if(!equal(h,"HDR3",4) || !published) { pos=4096;break; }if(!read_record(base(i)+pos,h)) return 0;
            unsigned n=h[4]|((unsigned)h[5]<<8),key=h[6]|((unsigned)(h[7]>>3)<<8),seq=le32(h+8);Index *e=&index_table[key];if(!e->address || seq>e->sequence || (seq==e->sequence && sectors[i].epoch>sectors[(e->address-STORE_BASE)/4096].epoch)) use_record(key,h[7]&7,seq,base(i)+pos,n);pos+=record_size(n);platform_poll(); }
        sectors[i].end=pos;if(sectors[i].epoch>newest) { newest=sectors[i].epoch;active_sector=i; }
    }
    if(!index_table[KEY_CONFIG].address) {
        if(sequence || valid || !erased(STORE_BASE,STORE_END-STORE_BASE)) return fail();if(!writable) return 1;if(!defaults()) return fail();storage_ok=1;sectors[0].valid=0;return storage_commit();
    }
    if(index_table[KEY_IMPORT].address) { uint8_t range[8];if(index_table[KEY_IMPORT].length!=48 || !flash_read_safe(index_table[KEY_IMPORT].address+32,range,8)) return 0;committed_first=le32(range);committed_last=le32(range+4); }
    for(unsigned i=0;i<FIDO_SLOTS;i++) if(index_table[i].kind==3 && !credential_used(i)) memset(&index_table[i],0,sizeof(Index));
    if(!core_decode() || !hot_decode()) return 0;
    if(!storage_blob_reload()) return 0;
    if(!core_valid()) return 0;
    for(unsigned i=0;i<FIDO_SLOTS;i++) if(index_table[RP_KEY(i)].address && index_table[RP_KEY(i)].kind==1) { uint8_t p[319];unsigned n=index_table[RP_KEY(i)].length;if(n<3 || n>sizeof(p) || !flash_read_safe(index_table[RP_KEY(i)].address+32,p,n) || !p[0] || p[0]>253 || p[1]>64 || n!=2u+p[0]+p[1]) return 0;(void)rp_hash(i); }
    if(!refs() || (!index_table[KEY_BLOB].address && credential_count())) return fail();storage_ok=1;if(writable && !index_table[KEY_BLOB].address && !storage_commit()) return fail();
    for(unsigned i=0;i<FIDO_SLOTS;i++) if(credential_used(i)) { Credential c;if(!credential_read(i,&c)) { wipe(&c,sizeof(c));return fail(); }wipe(&c,sizeof(c));platform_poll(); }if(preserve && saved_limit==state.sign_counter && equal(saved_id,state.device_id,sizeof(saved_id))) { counter_next=saved_next;counter_limit=saved_limit; }return 1;
}
int storage_load(void) { return load_storage(1,0)?1:fail(); }
int storage_reload(void) { return load_storage(1,1)?1:fail(); }
int storage_probe(void) { int ok=load_storage(0,0);storage_ok=0;wipe(auth_key,sizeof(auth_key));wipe(&state,sizeof(state));return ok; }
int storage_reset(void) { if(!operation_commit()) return 0;session_reset();storage_ok=0;for(unsigned a=STORE_BASE;a<STORE_END;a+=4096) if(!flash_erase_safe(a)) return 0;return storage_load(); }
int credential_used(unsigned slot) { return slot<FIDO_SLOTS && index_table[slot].address && (index_table[slot].kind==1 || index_table[slot].kind==4 || (index_table[slot].kind==3 && index_table[slot].sequence>=committed_first && index_table[slot].sequence<=committed_last)); }
int credential_reserved(unsigned slot) { return credential_used(slot) || (slot<FIDO_SLOTS && import_active && index_table[slot].kind==3 && index_table[slot].sequence>=import_first); }
unsigned credential_rp_index(unsigned slot) { uint8_t b[74];if(!credential_used(slot) || !flash_read_safe(index_table[slot].address+32,b,74)) return FIDO_SLOTS;unsigned rp=b[64]|((unsigned)b[73]<<8);return rp<FIDO_SLOTS?rp:FIDO_SLOTS; }
const uint8_t *credential_rp(unsigned slot) { static uint8_t zero[32];unsigned rp=credential_rp_index(slot);return rp<FIDO_SLOTS?rp_hash(rp):zero; }
int credential_id_matches(unsigned slot,const uint8_t id[64]) { uint8_t b[64];return credential_used(slot) && flash_read_safe(index_table[slot].address+32,b,64) && equal(b,id,64); }
unsigned credential_count(void) { unsigned count=0;for(unsigned i=0;i<FIDO_SLOTS;i++) count+=credential_used(i);return count; }
unsigned credential_remaining(void) { unsigned free=FIDO_SLOTS-credential_count(),bytes=storage_free_bytes(),estimate=bytes/record_size(75);return free<estimate?free:estimate; }
unsigned credential_remaining_worst(void) { unsigned free=FIDO_SLOTS-credential_count(),bytes=storage_free_bytes(),cost=record_size(74+4*64)+record_size(319),reserve=record_size(CORE_SIZE)+record_size(48)+record_size(40)+record_size(4)+record_size(12),estimate=(bytes>reserve?bytes-reserve:0)/cost;return free<estimate?free:estimate; }
int credential_decode(const uint8_t *id,unsigned n,const uint8_t rp[32],Credential *c);
static unsigned credential_core(const uint8_t b[74]) { return 74u+b[65]+b[66]+b[67]+(b[68]&127); }
int credential_id_read(const Credential *c,unsigned at,void *out,unsigned n) { unsigned length=c->id_len?c->id_len:64;if(at>length || n>length-at) return 0;if(!c->external) { memcpy(out,c->id+at,n);return 1; }if(!c->source || c->source>FIDO_SLOTS) return 0;Index *e=&index_table[c->source-1];uint8_t b[74];return flash_read_safe(e->address+32,b,74) && flash_read_safe(e->address+32+credential_core(b)+2+at,out,n); }
int credential_match(unsigned slot,const void *id,unsigned n) { if(!credential_used(slot)) return 0;Index *e=&index_table[slot];uint8_t b[74],part[64];if(!flash_read_safe(e->address+32,b,74)) return 0;if(!(b[2]&64)) return n==64 && equal(b,id,64);unsigned pos=credential_core(b);uint8_t len[2];if(!flash_read_safe(e->address+32+pos,len,2) || n!=(unsigned)(len[0]|len[1]<<8)) return 0;for(unsigned at=0;at<n;at+=sizeof(part)) { unsigned z=n-at;if(z>sizeof(part)) z=sizeof(part);if(!flash_read_safe(e->address+34+pos+at,part,z) || !equal(part,(const uint8_t *)id+at,z)) return 0; }return 1; }
static int extra_crypt(int enc,const Credential *c,const void *id,unsigned n,const void *in,void *out,uint8_t tag[16]) { uint8_t key[32],aad[128];hkdf256(state.master_key,"import secret",c->id,64,key);memcpy(aad,c->id,64);memcpy(aad+64,c->rp,32);hash256(id,n,aad+96);int ok=ccm_bytes(enc,key,c->id+4,12,aad,128,in,96,out,tag);wipe(key,32);wipe(aad,128);return ok; }
int credential_read(unsigned slot,Credential *c) {
    if(!credential_used(slot) && !credential_reserved(slot)) return 0;uint8_t b[MAX_RECORD],rpdata[319];Index *e=&index_table[slot];if(e->length<74 || e->length>sizeof(b) || !checked(slot) || !flash_read_safe(e->address+32,b,e->length)) return 0;
    unsigned rp=b[64]|((unsigned)b[73]<<8),user=b[65],name=b[66],display=b[67],blob=b[68]&127,pos=credential_core(b);if(rp>=FIDO_SLOTS || user>64 || name>64 || display>64 || blob>64 || pos>e->length) return 0;
    Index *r=&index_table[RP_KEY(rp)];if(!r->address || r->kind!=1 || r->length<3 || r->length>sizeof(rpdata) || !checked(RP_KEY(rp)) || !flash_read_safe(r->address+32,rpdata,r->length) || !rpdata[0] || rpdata[0]>253 || rpdata[1]>64 || r->length!=2u+rpdata[0]+rpdata[1]) return 0;
    wipe(c,sizeof(*c));if(!credential_decode(b,64,rp_hash(rp),c) || !c->resident) return 0;c->rp_len=rpdata[0];c->rp_name_len=rpdata[1];memcpy(c->rp_id,rpdata+2,c->rp_len);memcpy(c->rp_name,rpdata+2+c->rp_len,c->rp_name_len);c->created=le32(b+69);if(!c->created) return 0;
    c->user_len=user;c->name_len=name;c->display_len=display;c->blob_len=blob;c->backed_up=b[68]>>7;c->source=slot+1;unsigned z=74;memcpy(c->user,b+z,user);z+=user;memcpy(c->user_name,b+z,name);z+=name;memcpy(c->display_name,b+z,display);z+=display;memcpy(c->blob,b+z,blob);
    int ok=1;if(c->external) { unsigned length=pos+2<=e->length?(unsigned)(b[pos]|b[pos+1]<<8):0;uint8_t secrets[96];ok=length && length<=1023 && e->length>=pos+2+length+113 && extra_crypt(0,c,b+pos+2,length,b+pos+2+length,secrets,b+pos+2+length+96);if(ok) { c->id_len=length;memcpy(c->secret,secrets,64);memcpy(c->large_key,secrets+64,32);unsigned at=pos+2+length+112;c->rp_name_len=b[at];ok=c->rp_name_len<=64 && e->length==at+1+c->rp_name_len;if(ok) memcpy(c->rp_name,b+at+1,c->rp_name_len); }wipe(secrets,96); }else ok=e->length==pos;wipe(b,sizeof(b));wipe(rpdata,sizeof(rpdata));platform_poll();return ok;
}
static int save_credential(unsigned slot,const Credential *c,const void *external,unsigned external_n,unsigned kind) {
    storage_full=0;if(!storage_ok || slot>=FIDO_SLOTS || !c->used || !c->resident || c->user_len>64 || c->name_len>64 || c->display_len>64 || c->blob_len>64 || !c->rp_len || c->rp_len>253 || c->rp_name_len>64 || (c->external && (!external_n || external_n>1023))) return 0;
    uint8_t b[MAX_RECORD];unsigned core=74+c->user_len+c->name_len+c->display_len+c->blob_len,pos=core;
    if(c->external) { b[pos++]=external_n;b[pos++]=external_n>>8;if(external) memcpy(b+pos,external,external_n);else if(!credential_id_read(c,0,b+pos,external_n)) return 0;uint8_t secrets[96];memcpy(secrets,c->secret,64);memcpy(secrets+64,c->large_key,32);int ok=extra_crypt(1,c,b+pos,external_n,secrets,b+pos+external_n,b+pos+external_n+96);wipe(secrets,96);if(!ok) return 0;pos+=external_n+112;b[pos++]=c->rp_name_len;memcpy(b+pos,c->rp_name,c->rp_name_len);pos+=c->rp_name_len; }
    unsigned rp=NO_KEY;for(unsigned i=0;i<FIDO_SLOTS;i++) if(index_table[RP_KEY(i)].address && index_table[RP_KEY(i)].kind==1 && equal(rp_hash(i),c->rp,32)) { rp=i;break; }
    unsigned old=index_table[slot].address?record_size(index_table[slot].length):0,required=storage_live_bytes()-old+record_size(pos)+(rp==NO_KEY?record_size(2+c->rp_len+c->rp_name_len):0);if(required>(STORE_SECTORS-1)*(4096-SECTOR_HEADER)) { storage_full=1;wipe(b,sizeof(b));return 0; }
    if(rp==NO_KEY) { for(unsigned i=0;i<FIDO_SLOTS;i++) if(!rp_refs[i]) { rp=i;break; }if(rp==NO_KEY) { storage_full=1;wipe(b,sizeof(b));return 0; }uint8_t rpdata[319];rpdata[0]=c->rp_len;rpdata[1]=c->rp_name_len;memcpy(rpdata+2,c->rp_id,c->rp_len);memcpy(rpdata+2+c->rp_len,c->rp_name,c->rp_name_len);pending_rp=rp;if(!append(RP_KEY(rp),1,rpdata,2+c->rp_len+c->rp_name_len)) { pending_rp=NO_KEY;wipe(b,sizeof(b));return 0; }rp_cache_id[0]=rp_cache_id[1]=NO_KEY; }
    pending_rp=rp;memcpy(b,c->id,64);b[64]=rp;b[73]=rp>>8;b[65]=c->user_len;b[66]=c->name_len;b[67]=c->display_len;b[68]=c->blob_len|(c->backed_up?128:0);putle32(b+69,c->created?c->created:sequence+1);unsigned at=74;memcpy(b+at,c->user,c->user_len);at+=c->user_len;memcpy(b+at,c->user_name,c->name_len);at+=c->name_len;memcpy(b+at,c->display_name,c->display_len);at+=c->display_len;memcpy(b+at,c->blob,c->blob_len);
    int ok=0;if(index_table[slot].address && index_table[slot].kind==kind && index_table[slot].length==pos) { if(!checked(slot)) { pending_rp=NO_KEY;wipe(b,sizeof(b));return 0; }if(same_payload(slot,b,pos)) ok=operation_commit();else ok=append(slot,kind,b,pos); }else ok=append(slot,kind,b,pos);pending_rp=NO_KEY;wipe(b,sizeof(b));if(ok && !refs()) return fail();return ok;
}
int credential_save(unsigned slot,const Credential *c) { return save_credential(slot,c,0,c->external?c->id_len:0,import_active?3:1); }
int credential_save_external(unsigned slot,const Credential *c,const void *id,unsigned n) { return save_credential(slot,c,id,n,import_active?3:1); }
void storage_import_abort(void) { if(import_active) { import_active=0;for(unsigned i=0;i<FIDO_SLOTS;i++) if(index_table[i].kind==3 && !credential_used(i)) memset(&index_table[i],0,sizeof(Index));if(!refs()) storage_ok=0; } }
static int credential_generation(unsigned *out) {
    unsigned latest=committed_last;Index *e=&index_table[KEY_GENERATION];if(e->address) { uint8_t b[4];if(e->kind || e->length!=4 || !flash_read_safe(e->address+32,b,4)) return fail();latest=le32(b)>latest?le32(b):latest; }
    /* Normalized imports are covered by committed_last; their copy sequence is not a mutation. */
    for(unsigned i=0;i<FIDO_SLOTS;i++) if(index_table[i].address && index_table[i].kind!=4 && (index_table[i].kind!=3 || credential_used(i)) && index_table[i].sequence>latest) latest=index_table[i].sequence;*out=latest;return 1;
}
int storage_import_begin(void) { if(import_active || storage_blob_staging) return 0;unsigned generation;uint8_t b[4];if(!credential_generation(&generation)) return 0;putle32(b,generation);if(!same_payload(KEY_GENERATION,b,4) && !append(KEY_GENERATION,0,b,4)) return 0;wipe(import_blob,40);import_active=1;import_first=sequence+1;return 1; }
int storage_import_finish(void) {
    if(!import_active) return 0;if(index_table[KEY_IMPORT].address && index_table[KEY_IMPORT].sequence>index_table[KEY_BLOB].sequence) { uint8_t m[40];if(!flash_read_safe(index_table[KEY_IMPORT].address+40,m,40) || (le32(m+4) && !append(KEY_BLOB,0,m,40))) return 0; }
    for(unsigned i=0;i<FIDO_SLOTS;i++) if(credential_used(i) && index_table[i].kind==3) { Index *r=&index_table[i];uint8_t b[MAX_RECORD];unsigned n=r->length;int ok=n<=sizeof(b) && flash_read_safe(r->address+32,b,n) && append(i,4,b,n);wipe(b,sizeof(b));if(!ok) return 0; }
    uint8_t range[48];putle32(range,import_first);putle32(range+4,sequence);memcpy(range+8,import_blob,40);if(!append(KEY_IMPORT,0,range,48)) return 0;committed_first=le32(range);committed_last=le32(range+4);import_active=0;return refs() && storage_blob_reload()?1:fail();
}
int credential_delete(unsigned slot) { if(!credential_used(slot)) return 0;if(!append(slot,2,0,0)) return 0;return refs()?1:fail(); }
int credential_counter(uint32_t *counter) { if(counter_next==counter_limit) { uint32_t previous=state.sign_counter;if(previous>0xffffffffu-64) return 0;state.sign_counter=previous+64;if(!storage_hot_commit()) return 0;counter_next=previous;counter_limit=state.sign_counter; }*counter=++counter_next;return 1; }

unsigned credential_created(unsigned slot) { uint8_t b[4];return credential_used(slot) && flash_read_safe(index_table[slot].address+101,b,4)?le32(b):0; }

/* Reconstruct a stable random state from the committed mutation generation.
 * HMAC-DRBG uses a per-reset 384-bit seed and a domain-separated generation;
 * GC preserves sequence numbers, so it does not invalidate a client cache. */
int storage_credential_state(uint8_t out[16]) {
    unsigned latest;if(!credential_generation(&latest)) { wipe(out,16);return 0; }
    struct tc_hmac_prng_struct generator;uint8_t seed[48],context[24]="CTAP credStoreState";memcpy(seed,state.master_key,32);memcpy(seed+32,state.store_state,16);putle32(context+20,latest);int ok=storage_ok && tc_hmac_prng_init(&generator,context,sizeof(context)) && tc_hmac_prng_reseed(&generator,seed,sizeof(seed),0,0) && tc_hmac_prng_generate(out,16,&generator)==1 && !crypto_fault;wipe(&generator,sizeof(generator));wipe(seed,sizeof(seed));wipe(context,sizeof(context));if(!ok) wipe(out,16);return ok;
}
