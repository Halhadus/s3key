/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "key.h"
#include "smartcard.h"
#include "transport.h"
#include "board.h"
#include "esp_task_wdt.h"
#include "sdkconfig.h"
#include "driver/gpio.h"
#include "esp_timer.h"
#include "esp_partition.h"
#include "esp_ota_ops.h"
#include "esp_app_desc.h"
#include "esp_flash_encrypt.h"
#include "esp_secure_boot.h"
#include "esp_efuse.h"
#include "esp_efuse_table.h"
#include "security_policy.h"
#include "esp_hmac.h"
#include "esp_heap_caps.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
int application_ready,recovery_mode;
unsigned boot_status;
static const esp_partition_t *store,*objects;
uint32_t ticks(void) { return (uint32_t)(esp_timer_get_time()/1000); }
void stack_clear_unused(void) { static portMUX_TYPE mux=portMUX_INITIALIZER_UNLOCKED;uint8_t *low=pxTaskGetStackStart(0);uintptr_t sp;portENTER_CRITICAL(&mux);__asm__ volatile("mov %0, a1":"=a"(sp));stack_clear_range(low,sp);__asm__ volatile("":::"memory");portEXIT_CRITICAL(&mux); }
void key_watchdog(unsigned ms) { (void)ms;platform_poll();taskYIELD(); }
int user_presence_hold(unsigned timeout_ms,unsigned hold_ms) {
    unsigned start=ticks(),stable=ticks(),released=0;presence_status(1);
    while((uint32_t)(ticks()-start)<timeout_ms) { platform_poll();if(operation_cancelled() || !transport_mounted()) break;int high=gpio_get_level(CONFIG_S3KEY_PRESENCE_GPIO);
#if CONFIG_S3KEY_SECOND_BUTTON_GPIO >= 0
        if(!gpio_get_level(CONFIG_S3KEY_SECOND_BUTTON_GPIO)) break;
#endif
        if(!released) { if(!high) stable=ticks();else if((uint32_t)(ticks()-stable)>=25) { released=1;stable=ticks(); } }
        else if(high) stable=ticks();else if((uint32_t)(ticks()-stable)>=hold_ms) { presence_status(0);return 1; }
        vTaskDelay(1);
    }presence_status(0);return 0;
}
int user_presence(unsigned timeout_ms) { return user_presence_hold(timeout_ms,25); }
static int range(unsigned a,unsigned n) { return store && a>=STORE_BASE && a<=STORE_END && n<=STORE_END-a; }
int flash_read_safe(unsigned a,void *out,unsigned n) {
    if(!range(a,n)) return 0;uint8_t raw[256],plain[256];uint8_t *p=out;
    while(n) { unsigned at=a&~15u,skip=a&15u,z=n;if(z>sizeof(raw)-skip) z=sizeof(raw)-skip;unsigned size=(z+skip+15)&~15u;if(esp_partition_read_raw(store,at-STORE_BASE,raw,size)!=ESP_OK) return 0;unsigned blank=1;for(unsigned i=0;i<size;i++) blank&=raw[i]==255;
        if(blank) memset(plain,255,size);else { if(esp_partition_read(store,at-STORE_BASE,plain,size)!=ESP_OK) return 0;for(unsigned b=0;b<size;b+=16) { unsigned erased=1;for(unsigned i=0;i<16;i++) erased&=raw[b+i]==255;if(erased) memset(plain+b,255,16); } }memcpy(p,plain+skip,z);p+=z;a+=z;n-=z;
    }wipe(plain,sizeof(plain));return 1;
}
int flash_erase_safe(unsigned a) { return range(a,4096) && !(a&4095) && esp_partition_erase_range(store,a-STORE_BASE,4096)==ESP_OK; }
int flash_write_safe(unsigned a,const void *input,unsigned n) {
    if(n>STORE_END-STORE_BASE) return 0;unsigned padded=(n+15)&~15u;if(!n) return 1;if((a&15) || !range(a,padded)) return 0;const uint8_t *p=input;uint8_t block[256],old[256];
    while(n) { unsigned z=n>sizeof(block)?sizeof(block):n,size=(z+15)&~15u;if(esp_partition_read_raw(store,a-STORE_BASE,old,size)!=ESP_OK) return 0;for(unsigned i=0;i<size;i++) if(old[i]!=255) return 0;memset(block,255,size);memcpy(block,p,z);if(esp_partition_write(store,a-STORE_BASE,block,size)!=ESP_OK) { wipe(block,sizeof(block));return 0; }a+=size;p+=z;n-=z;platform_poll();
    }wipe(block,sizeof(block));return 1;
}
int hardware_aes128(const uint8_t key[16],const uint8_t in[16],uint8_t out[16]) { uint8_t iv[16]={0};return aes_cbc_key(1,key,128,iv,in,16,out); }
unsigned hardware_health(uint8_t *out) { unsigned v[]={0x334b5953,1,FIRMWARE_VERSION,boot_status,!!crypto_fault,!!storage_ok,esp_secure_boot_enabled(),esp_flash_encryption_enabled(),esp_efuse_read_field_bit(ESP_EFUSE_DIS_USB_JTAG),esp_efuse_read_field_bit(ESP_EFUSE_DIS_PAD_JTAG),heap_caps_get_total_size(MALLOC_CAP_SPIRAM),heap_caps_get_free_size(MALLOC_CAP_INTERNAL),FIDO_SLOTS,credential_count(),storage_free_bytes(),esp_efuse_read_field_bit(ESP_EFUSE_DIS_USB_SERIAL_JTAG_DOWNLOAD_MODE) && esp_efuse_read_field_bit(ESP_EFUSE_DIS_USB_OTG_DOWNLOAD_MODE)};for(unsigned i=0;i<16;i++) putle32(out+4*i,v[i]);return sizeof(v); }
void board_reboot(void) { vTaskDelay(pdMS_TO_TICKS(100));esp_restart(); }
int platform_init(void) {
    if(CONFIG_S3KEY_PRESENCE_GPIO==19 || CONFIG_S3KEY_PRESENCE_GPIO==20) return 0;
#if CONFIG_S3KEY_RGB_GPIO >= 0
    if(CONFIG_S3KEY_RGB_GPIO==CONFIG_S3KEY_PRESENCE_GPIO || CONFIG_S3KEY_RGB_GPIO==CONFIG_S3KEY_SECOND_BUTTON_GPIO || CONFIG_S3KEY_RGB_GPIO==19 || CONFIG_S3KEY_RGB_GPIO==20) return 0;
#endif
    gpio_config_t button={.pin_bit_mask=1ULL<<CONFIG_S3KEY_PRESENCE_GPIO,.mode=GPIO_MODE_INPUT,.pull_up_en=GPIO_PULLUP_ENABLE};if(gpio_config(&button)!=ESP_OK) return 0;
#if CONFIG_S3KEY_SECOND_BUTTON_GPIO >= 0
    if(CONFIG_S3KEY_SECOND_BUTTON_GPIO==CONFIG_S3KEY_PRESENCE_GPIO || CONFIG_S3KEY_SECOND_BUTTON_GPIO==19 || CONFIG_S3KEY_SECOND_BUTTON_GPIO==20) return 0;button.pin_bit_mask=1ULL<<CONFIG_S3KEY_SECOND_BUTTON_GPIO;if(gpio_config(&button)!=ESP_OK) return 0;
#endif
    if(!board_led_init()) return 0;
    store=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,0x40,"credentials");if(!store || store->address!=STORE_BASE || store->size!=STORE_END-STORE_BASE) return 0;
    objects=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,0x41,"objects");if(!objects || objects->address!=OBJECT_BASE || objects->size!=OBJECT_SIZE || !objects->encrypted) return 0;
    if(esp_efuse_get_key_purpose(EFUSE_BLK_KEY0)!=ESP_EFUSE_KEY_PURPOSE_HMAC_UP || esp_efuse_get_key_purpose(EFUSE_BLK_KEY1)!=ESP_EFUSE_KEY_PURPOSE_HMAC_DOWN_DIGITAL_SIGNATURE || !esp_secure_boot_enabled() || !esp_flash_encryption_enabled() || !esp_efuse_read_field_bit(ESP_EFUSE_DIS_USB_JTAG) || !esp_efuse_read_field_bit(ESP_EFUSE_DIS_PAD_JTAG)) return 0;
    if(!s3_roots_provisioned()) return 0;
    if(esp_get_flash_encryption_mode()!=ESP_FLASH_ENC_MODE_RELEASE || !store->encrypted || !esp_efuse_read_field_bit(ESP_EFUSE_ENABLE_SECURITY_DOWNLOAD) || esp_efuse_read_field_bit(ESP_EFUSE_DIS_DOWNLOAD_MODE) || !esp_efuse_read_field_bit(ESP_EFUSE_DIS_USB_SERIAL_JTAG_DOWNLOAD_MODE) || !esp_efuse_read_field_bit(ESP_EFUSE_DIS_USB_OTG_DOWNLOAD_MODE)) return 0;
    return 1;
}

int object_flash_read(unsigned offset,void *out,unsigned n) { if(!objects || offset>OBJECT_SIZE || n>OBJECT_SIZE-offset) return 0;uint8_t raw[256],plain[256];uint8_t *p=out;int ok=1;while(n && ok) { unsigned at=offset&~15u,skip=offset&15u,z=n;if(z>256-skip) z=256-skip;unsigned size=(z+skip+15)&~15u;if(esp_partition_read_raw(objects,at,raw,size)!=ESP_OK) { ok=0;break; }unsigned blank=1;for(unsigned i=0;i<size;i++) blank&=raw[i]==255;if(blank) memset(plain,255,size);else { if(esp_partition_read(objects,at,plain,size)!=ESP_OK) { ok=0;break; }for(unsigned b=0;b<size;b+=16) { unsigned erased=1;for(unsigned i=0;i<16;i++) erased&=raw[b+i]==255;if(erased) memset(plain+b,255,16); } }memcpy(p,plain+skip,z);p+=z;offset+=z;n-=z; }wipe(plain,sizeof(plain));wipe(raw,sizeof(raw));return ok; }
int object_flash_erase(unsigned offset) { return objects && !(offset&4095) && offset<=OBJECT_SIZE-4096 && esp_partition_erase_range(objects,offset,4096)==ESP_OK; }
int object_flash_write(unsigned offset,const void *input,unsigned n) { if(!objects || (offset&15) || n>OBJECT_SIZE || offset>OBJECT_SIZE || ((n+15)&~15u)>OBJECT_SIZE-offset) return 0;const uint8_t *p=input;uint8_t block[256],raw[256];int ok=1;while(n && ok) { unsigned z=n>256?256:n,size=(z+15)&~15u;if(esp_partition_read_raw(objects,offset,raw,size)!=ESP_OK) { ok=0;break; }for(unsigned i=0;i<size;i++) if(raw[i]!=255) ok=0;if(!ok) break;memset(block,255,size);memcpy(block,p,z);if(esp_partition_write(objects,offset,block,size)!=ESP_OK) { ok=0;break; }p+=z;offset+=size;n-=z;platform_poll(); }wipe(block,sizeof(block));wipe(raw,sizeof(raw));return ok; }
