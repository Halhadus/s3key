/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "runtime.h"
#include "rom_api.h"
#include "image.h"
#include "authenticator.h"
#include "mbedtls/sha256.h"
#include "soc/ext_mem_defs.h"
static const ImageSlot slots[2]={{APP_BASE,APP_SIZE},{APP_SECOND_BASE,APP_SIZE}};
typedef struct { uint32_t sequence;uint8_t label[20];uint32_t state,crc; } Selection;
static unsigned transfer;
static const ImageSlot *destination;
static size_t wanted,written,buffered;
static uint8_t tail[16];
static int slot_id(const ImageSlot *slot) { return slot==slots?0:slot==slots+1?1:-1; }
static int selection_eligible(const Selection *r) { return r->state==IMAGE_NEW || r->state==IMAGE_PENDING || r->state==IMAGE_VALID || r->state==IMAGE_UNDEFINED; }
static int selection_known(const Selection *r) { return r->sequence && r->sequence!=UINT32_MAX && (selection_eligible(r) || r->state==IMAGE_INVALID || r->state==IMAGE_ABORTED) && r->crc==~crc32_update(0,&r->sequence,4); }
static int selection_slot(const Selection records[2],unsigned slot) { int latest=-1;for(unsigned i=0;i<2;i++) if(selection_known(records+i) && (records[i].sequence-1)%2==slot && (latest<0 || records[i].sequence>records[latest].sequence)) latest=i;return latest; }
static int read_selection(Selection records[2],int *active) {
    *active=-1;for(unsigned i=0;i<2;i++) if(!s3_flash_read(OTA_DATA_BASE+i*4096,records+i,sizeof(Selection),1)) return 0;for(unsigned slot=0;slot<2;slot++) { int i=selection_slot(records,slot);if(i>=0 && selection_eligible(records+i) && (*active<0 || records[i].sequence>records[*active].sequence)) *active=i; }return 1;
}
const ImageSlot *image_running(void) {
    extern uint32_t s3_image_address(void);uint32_t address=s3_image_address();return address==APP_BASE?slots:address==APP_SECOND_BASE?slots+1:0;
}
const ImageSlot *image_next(void) { const ImageSlot *running=image_running();return running==slots?slots+1:running==slots+1?slots:0; }
int image_state(const ImageSlot *slot,unsigned *state) { int id=slot_id(slot),active;Selection r[2];if(id<0 || !state || !read_selection(r,&active)) return -1;int own=selection_slot(r,(unsigned)id);if(own<0) { if(active>=0) return -1;*state=IMAGE_VALID;return 0; }if(!selection_eligible(r+own)) return -1;*state=r[own].state;return 0; }
int image_description(const ImageSlot *slot,ImageDescription *description) { if(slot_id(slot)<0 || !description || !s3_flash_read(slot->address+32,description,sizeof(*description),1) || description->magic!=0xabcd5432) return -1;return 0; }
int image_matches(const ImageSlot *slot,size_t length,const uint8_t expected[32]) { if(slot_id(slot)<0 || length<8192 || length>slot->size || (length&4095)) return 0;mbedtls_sha256_context ctx;uint8_t block[256],digest[32];mbedtls_sha256_init(&ctx);int ok=!mbedtls_sha256_starts(&ctx,0);for(size_t at=0;ok && at<length;at+=sizeof(block)) { ok=s3_flash_read(slot->address+at,block,sizeof(block),1) && !mbedtls_sha256_update(&ctx,block,sizeof(block));platform_poll(); }ok=ok && !mbedtls_sha256_finish(&ctx,digest);mbedtls_sha256_free(&ctx);int same=ok && equal(digest,expected,32);wipe(block,sizeof(block));wipe(digest,sizeof(digest));return !ok?-1:same?(image_verify(slot,length)?1:-1):0; }
static int publish(unsigned copy,const Selection *record) {
    uint8_t page[32];memcpy(page,record,32);return s3_flash_erase(OTA_DATA_BASE+copy*4096,4096) && s3_flash_write(OTA_DATA_BASE+copy*4096,page,32,1);
}
int image_begin(const ImageSlot *slot,size_t length,unsigned *handle) {
    if(transfer || !slot || slot!=image_next() || !handle || length<8192 || length>slot->size || (length&4095)) return -1;Selection r[2];int active;if(!read_selection(r,&active)) return -1;int own=selection_slot(r,(unsigned)slot_id(image_running()));if(own>=0 && r[own].state==IMAGE_PENDING) return -1;if(active>=0 && (r[active].sequence-1)%2==(unsigned)slot_id(slot) && (r[active].state==IMAGE_NEW || r[active].state==IMAGE_PENDING)) return -1;destination=slot;wanted=length;written=buffered=0;transfer=1;*handle=1;return 0;
}
int image_abort(unsigned handle) { if(handle!=1 || !transfer) return -1;transfer=0;destination=0;wanted=written=buffered=0;wipe(tail,sizeof(tail));return 0; }
static int program_image(const void *data,unsigned n) { const uint8_t *p=data;while(n) { unsigned at=written&4095u,z=4096-at;if(z>n) z=n;if((!at && !s3_flash_erase(destination->address+written,4096)) || !s3_flash_write(destination->address+written,p,z,1)) { image_abort(1);return 0; }written+=z;p+=z;n-=z;platform_poll(); }return 1; }
int image_write(unsigned handle,const void *input,size_t length) {
    if(handle!=1 || !transfer || !input || length>wanted-written-buffered) return -1;const uint8_t *p=input;while(length) { if(buffered || length<16) { unsigned n=16-buffered;if(n>length) n=length;memcpy(tail+buffered,p,n);buffered+=n;p+=n;length-=n;if(buffered==16) { if(!program_image(tail,16)) return -1;buffered=0;wipe(tail,16); } }else { unsigned n=length&~15u;if(!program_image(p,n)) return -1;p+=n;length-=n; } }return 0;
}
int image_finish(unsigned handle) { if(handle!=1 || !transfer) return -1;int ok=written+buffered==wanted && !buffered && image_verify(destination,wanted);image_abort(handle);return ok?0:-1; }
int image_select(const ImageSlot *slot) {
    int id=slot_id(slot),active;Selection r[2];if(id<0 || slot==image_running() || !read_selection(r,&active)) return -1;uint32_t sequence=active<0?1:r[active].sequence+1;if(!sequence || sequence==UINT32_MAX) return -1;if((sequence-1)%2!=(unsigned)id) { if(++sequence==UINT32_MAX) return -1; }Selection next;memset(&next,255,sizeof(next));next.sequence=sequence;next.state=IMAGE_NEW;next.crc=~crc32_update(0,&next.sequence,4);return publish(active==0?1:0,&next)?0:-1;
}
int image_confirm(void) { Selection r[2];int active;if(!read_selection(r,&active) || active<0 || (r[active].sequence-1)%2!=(unsigned)slot_id(image_running())) return -1;if(r[active].state==IMAGE_VALID) return 0;r[active].state=IMAGE_VALID;return publish(active,r+active)?0:-1; }
int image_rollback(void) { Selection r[2];int active;if(!read_selection(r,&active) || active<0 || (r[active].sequence-1)%2!=(unsigned)slot_id(image_running())) return -1;r[active].state=IMAGE_INVALID;if(!publish(active,r+active)) return -1;s3_reset(); }
static int region(uint32_t address,uint32_t size,uint32_t low,uint32_t high) { return address>=low && address<=high && size<=high-address; }
int image_verify(const ImageSlot *slot,size_t length) {
    if(slot_id(slot)<0 || length<8192 || length>slot->size || (length&4095)) return 0;uint8_t h[24],segment[8];if(!s3_flash_read(slot->address,h,24,1) || h[0]!=0xe9 || !h[1] || h[1]>16 || h[12]!=9 || h[13] || h[23]!=1) return 0;uint32_t entry=le32(h+4),at=24,signed_length=length-4096;uint8_t checksum=0xef;int entry_found=0;uint32_t starts[16],sizes[16],offsets[16];unsigned drom=0,irom=0;
    for(unsigned i=0;i<h[1];i++) { if(at>signed_length-8 || !s3_flash_read(slot->address+at,segment,8,1)) return 0;uint32_t load=le32(segment),size=le32(segment+4);at+=8;if(size>signed_length-at || size>slot->size || (size&3)) return 0;int mapped=region(load,size,0x3c000000,0x3e000000) || region(load,size,0x42000000,0x44000000);int ram=region(load,size,0x3fc88000,0x3fcd7e00) || region(load,size,0x40378000,0x403c7e00);if(load && ((load&3) || (!mapped && !ram))) return 0;if(mapped) { if((load&65535)!=((slot->address+at)&65535) || !size || (region(load,size,0x3c000000,0x3e000000)?drom++:irom++)) return 0;uint32_t first=(load&SOC_MMU_VADDR_MASK)>>16,last=((load&SOC_MMU_VADDR_MASK)+size-1)>>16;if(last>=SOC_MMU_ENTRY_NUM-1) return 0;for(unsigned j=0;j<i;j++) if(region(starts[j],sizes[j],0x3c000000,0x3e000000) || region(starts[j],sizes[j],0x42000000,0x44000000)) { uint32_t pf=(starts[j]&SOC_MMU_VADDR_MASK)>>16,pl=((starts[j]&SOC_MMU_VADDR_MASK)+sizes[j]-1)>>16;if(first<=pl && pf<=last && ((slot->address+at)>>16)-first!=((slot->address+offsets[j])>>16)-pf) return 0; } }for(unsigned j=0;j<i;j++) if(load && starts[j] && size && sizes[j] && load<starts[j]+sizes[j] && starts[j]<load+size) return 0;starts[i]=load;sizes[i]=size;offsets[i]=at;if(entry>=load && entry-load<size && (region(load,size,0x40378000,0x403c7e00) || region(load,size,0x42000000,0x44000000))) entry_found=1;uint8_t data[256];for(unsigned off=0;off<size;off+=sizeof(data)) { unsigned n=size-off;if(n>sizeof(data)) n=sizeof(data);if(!s3_flash_read(slot->address+at+off,data,n,1)) return 0;for(unsigned j=0;j<n;j++) checksum^=data[j];platform_poll(); }at+=size;
    }
    if(!entry_found || !drom) return 0;uint32_t end=(at+16)&~15u;if(end>signed_length-32 || signed_length!=((end+32+4095)&~4095u)) return 0;uint8_t expected[32],actual[32],b[256],check;if(!s3_flash_read(slot->address+end-1,&check,1,1) || check!=checksum) return 0;mbedtls_sha256_context context;mbedtls_sha256_init(&context);int ok=!mbedtls_sha256_starts(&context,0);for(uint32_t off=0;ok && off<end;off+=sizeof(b)) { unsigned n=end-off;if(n>sizeof(b)) n=sizeof(b);ok=s3_flash_read(slot->address+off,b,n,1) && !mbedtls_sha256_update(&context,b,n);platform_poll(); }ok=ok && !mbedtls_sha256_finish(&context,actual) && s3_flash_read(slot->address+end,expected,32,1) && equal(expected,actual,32);mbedtls_sha256_free(&context);if(!ok) return 0;
    mbedtls_sha256_init(&context);ok=!mbedtls_sha256_starts(&context,0);for(uint32_t off=0;ok && off<signed_length;off+=sizeof(b)) { unsigned n=signed_length-off;if(n>sizeof(b)) n=sizeof(b);ok=s3_flash_read(slot->address+off,b,n,1) && !mbedtls_sha256_update(&context,b,n);platform_poll(); }ok=ok && !mbedtls_sha256_finish(&context,actual);mbedtls_sha256_free(&context);static uint8_t signature[4096] __attribute__((aligned(4)));RomBootKeys keys={0};uint8_t verified[32];ok=ok && s3_flash_read(slot->address+signed_length,signature,4096,1) && ets_secure_boot_read_key_digests(&keys)==0;keys.revoke=false;ok=ok && ets_secure_boot_verify_signature(signature,actual,&keys,verified)==0x3a5a5aa5 && equal(verified,actual,32);wipe(signature,sizeof(signature));wipe(actual,32);wipe(expected,32);wipe(verified,32);return ok;
}
