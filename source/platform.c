/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "authenticator.h"
#include "presence.h"
#include "led.h"
#include "touch.h"
#include "smartcard.h"
#include "transport.h"
#include "power.h"
#include "runtime.h"
#include "mmio.h"
#include "rom_api.h"
#include "target_config.h"
int application_ready,recovery_mode;
unsigned boot_status;
static unsigned store_ready,object_region_ready,psram_bytes;
void *platform_blob_buffer(void) { return store_ready && psram_bytes==2097152?(void *)S3_PSRAM:0; }
uint32_t ticks(void) { return s3_time_us()/1000; }
void __attribute__((noinline)) s3_window_spill(void) { __builtin_unwind_init(); }
void stack_clear_unused(void) { s3_window_spill();extern uint8_t __stack_bottom[];uintptr_t sp;uint32_t state=s3_irq_save();__asm__ volatile("mov %0, a1":"=a"(sp));stack_clear_range(__stack_bottom,sp);__asm__ volatile("":::"memory");s3_irq_restore(state); }
void platform_watchdog_poll(unsigned ms) { (void)ms;s3_watchdog_feed();platform_poll(); }
unsigned presence_inputs(void) { unsigned inputs=!s3_gpio_read(CONFIG_S3KEY_PRESENCE_GPIO)?PRESENCE_BUTTON:0;int touch=touch_read();inputs|=touch<0?PRESENCE_INVALID:touch?PRESENCE_TOUCH:0;
#if CONFIG_S3KEY_SECOND_BUTTON_GPIO >= 0
    if(!s3_gpio_read(CONFIG_S3KEY_SECOND_BUTTON_GPIO)) inputs|=PRESENCE_EXCLUDED;
#endif
    return inputs;
}
static int read_normalized(unsigned address,void *output,unsigned n) {
    if(n && !output) return 0;uint8_t raw[1024],plain[1024],*p=output;unsigned raw_used=0,plain_used=0;int ok=1;while(n) { unsigned at=address&~15u,skip=address&15u,z=n;if(z>sizeof(raw)-skip) z=sizeof(raw)-skip;unsigned size=(z+skip+15)&~15u;if(size>raw_used) raw_used=size;if(!s3_flash_read(at,raw,size,0)) { ok=0;break; }unsigned blank=1;for(unsigned i=0;i<size;i++) blank&=raw[i]==255;
        if(blank) memset(p,255,z);else { if(size>plain_used) plain_used=size;if(!s3_flash_read(at,plain,size,1)) { ok=0;break; }for(unsigned b=0;b<size;b+=16) { unsigned erased=1;for(unsigned i=0;i<16;i++) erased&=raw[b+i]==255;if(erased) memset(plain+b,255,16); }memcpy(p,plain+skip,z); }p+=z;address+=z;n-=z;
    }wipe(plain,plain_used);wipe(raw,raw_used);return ok;
}
static int write_erased(unsigned address,const void *input,unsigned n) {
    if(n && !input) return 0;const uint8_t *p=input;uint8_t block[256],raw[256];int ok=1;while(n && ok) { unsigned z=n>256?256:n,size=(z+15)&~15u;if(!s3_flash_read(address,raw,size,0)) { ok=0;break; }for(unsigned i=0;i<size;i++) if(raw[i]!=255) ok=0;if(!ok) break;memset(block,255,size);memcpy(block,p,z);if(!s3_flash_write(address,block,size,1)) { ok=0;break; }address+=size;p+=z;n-=z;platform_poll(); }wipe(block,sizeof(block));wipe(raw,sizeof(raw));return ok;
}
static int range(unsigned a,unsigned n) { return store_ready && a>=STORE_BASE && a<=STORE_END && n<=STORE_END-a; }
int flash_read_safe(unsigned a,void *out,unsigned n) { return range(a,n) && read_normalized(a,out,n); }
int flash_erase_safe(unsigned a) { return range(a,4096) && !(a&4095) && s3_flash_erase(a,4096); }
int flash_write_safe(unsigned a,const void *input,unsigned n) { return n<=STORE_END-STORE_BASE && !(a&15) && range(a,(n+15)&~15u) && write_erased(a,input,n); }
int object_flash_read(unsigned offset,void *out,unsigned n) { return object_region_ready && offset<=OBJECT_SIZE && n<=OBJECT_SIZE-offset && read_normalized(OBJECT_BASE+offset,out,n); }
int object_flash_erase(unsigned offset) { return object_region_ready && !(offset&4095) && offset<=OBJECT_SIZE-4096 && s3_flash_erase(OBJECT_BASE+offset,4096); }
int object_flash_write(unsigned offset,const void *input,unsigned n) { return object_region_ready && !(offset&15) && n<=OBJECT_SIZE && offset<=OBJECT_SIZE && ((n+15)&~15u)<=OBJECT_SIZE-offset && write_erased(OBJECT_BASE+offset,input,n); }
int vault_flash_read(unsigned offset,void *out,unsigned n) { return object_region_ready && offset<=VAULT_SIZE && n<=VAULT_SIZE-offset && read_normalized(VAULT_BASE+offset,out,n); }
int vault_flash_erase(unsigned offset) { return object_region_ready && !(offset&4095) && offset<=VAULT_SIZE-4096 && s3_flash_erase(VAULT_BASE+offset,4096); }
int vault_flash_write(unsigned offset,const void *input,unsigned n) { return object_region_ready && !(offset&15) && n<=VAULT_SIZE && offset<=VAULT_SIZE && ((n+15)&~15u)<=VAULT_SIZE-offset && write_erased(VAULT_BASE+offset,input,n); }
int hardware_aes128(const uint8_t key[16],const uint8_t in[16],uint8_t out[16]) { uint8_t iv[16]={0};return aes_cbc_key(1,key,128,iv,in,16,out); }
unsigned hardware_health(uint8_t *out) { unsigned v[]={0x334b5953,FIRMWARE_VERSION,boot_status,!!crypto_fault,!!storage_ok,!!ets_efuse_secure_boot_enabled(),!!ets_efuse_cache_encryption_enabled(),s3_efuse_field(0,118,1),s3_efuse_field(0,51,1),psram_bytes,s3_heap_available(),FIDO_SLOTS,credential_count(),storage_free_bytes(),s3_efuse_field(0,132,1) && s3_efuse_field(0,159,1)};for(unsigned i=0;i<15;i++) putle32(out+4*i,v[i]);unsigned n=sizeof(v)+power_health(out+sizeof(v));putle32(out+n,(storage_ok && !crypto_fault?application_security_state():0)|((unsigned)state.exportable<<16));return n+4; }
void platform_reboot(void) { s3_delay_us(100000);s3_reset(); }
static int partitions_valid(void) {
    static const struct { unsigned type,subtype,address,size;const char *name;unsigned flags; } expected[]={{1,0,OTA_DATA_BASE,8192,"otadata",0},{0,16,APP_BASE,APP_SIZE,"ota_0",0},{0,17,APP_SECOND_BASE,APP_SIZE,"ota_1",0},{1,64,STORE_BASE,STORE_END-STORE_BASE,"credentials",1},{1,66,VAULT_BASE,VAULT_SIZE,"vault",1},{1,65,OBJECT_BASE,OBJECT_SIZE,"objects",1}};
    uint8_t entry[32];for(unsigned i=0;i<sizeof(expected)/sizeof(*expected);i++) { if(!s3_flash_read(0xf000+32*i,entry,32,1) || entry[0]!=0xaa || entry[1]!=0x50 || entry[2]!=expected[i].type || entry[3]!=expected[i].subtype || le32(entry+4)!=expected[i].address || le32(entry+8)!=expected[i].size || memcmp(entry+12,expected[i].name,strlen(expected[i].name)+1) || le32(entry+28)!=expected[i].flags) return 0; }return 1;
}
int platform_init(void) {
    if(CONFIG_S3KEY_TOUCH_GPIO<1 || CONFIG_S3KEY_TOUCH_GPIO>14 || CONFIG_S3KEY_TOUCH_GPIO==CONFIG_S3KEY_PRESENCE_GPIO || CONFIG_S3KEY_TOUCH_GPIO==CONFIG_S3KEY_SECOND_BUTTON_GPIO || CONFIG_S3KEY_TOUCH_GPIO==CONFIG_S3KEY_RGB_GPIO) return 0;
    if(CONFIG_S3KEY_PRESENCE_GPIO==19 || CONFIG_S3KEY_PRESENCE_GPIO==20) return 0;
#if CONFIG_S3KEY_RGB_GPIO >= 0
    if(CONFIG_S3KEY_RGB_GPIO==CONFIG_S3KEY_PRESENCE_GPIO || CONFIG_S3KEY_RGB_GPIO==CONFIG_S3KEY_SECOND_BUTTON_GPIO || CONFIG_S3KEY_RGB_GPIO==19 || CONFIG_S3KEY_RGB_GPIO==20) return 0;
#endif
    s3_gpio_input(CONFIG_S3KEY_PRESENCE_GPIO,1);
#if CONFIG_S3KEY_SECOND_BUTTON_GPIO >= 0
    if(CONFIG_S3KEY_SECOND_BUTTON_GPIO==CONFIG_S3KEY_PRESENCE_GPIO || CONFIG_S3KEY_SECOND_BUTTON_GPIO==19 || CONFIG_S3KEY_SECOND_BUTTON_GPIO==20) return 0;s3_gpio_input(CONFIG_S3KEY_SECOND_BUTTON_GPIO,1);
#endif
    if(!led_init() || !touch_init() || !partitions_valid() || !s3_security_check()) return 0;psram_bytes=s3_psram_init();if(psram_bytes!=2097152 || !s3_external_memory_protect()) return 0;store_ready=object_region_ready=1;return 1;
}
