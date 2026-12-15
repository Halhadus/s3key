/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "runtime.h"
#include "rom_api.h"
#include "mmio.h"
#include "flash_bus.h"
#include "soc/ext_mem_defs.h"
#include <string.h>
#define FLASH_SIZE 0x400000u
#define READ_WINDOW 0x3d000000u
static uint32_t mapped=UINT32_MAX;
/* A blank read alone cannot prove erase completion after a power cut. */
static uint8_t erased_sectors[FLASH_SIZE/4096/8];
static void forget_erased(uint32_t address) { unsigned sector=address/4096;erased_sectors[sector/8]&=(uint8_t)~(1u<<(sector%8)); }
typedef S3BusGuard Guard;
static void S3_IRAM wait_cache(unsigned shift) { unsigned budget=1000000;while(((s3_read(0x600c4130)>>shift)&4095)!=1) if(!--budget) s3_panic(); }
Guard S3_IRAM s3_bus_enter(void) {
    Guard g;g.interrupt=s3_irq_save();Cache_WriteBack_All();
    g.instruction=rom_Cache_Suspend_ICache();wait_cache(0);
    g.data=rom_Cache_Suspend_DCache();wait_cache(12);
    g.misc=s3_read(0x60002034);s3_change(0x60002034,3,2);return g;
}
void S3_IRAM s3_bus_leave(Guard g) {
    s3_write(0x60002034,g.misc);Cache_Resume_DCache(g.data);
    Cache_Resume_ICache(g.instruction);s3_irq_restore(g.interrupt);
}
static int S3_IRAM raw_read(uint32_t address,void *out,unsigned size) { Guard g=s3_bus_enter();int ok=esp_rom_spiflash_read(address,out,size)==0;s3_bus_leave(g);return ok; }
static int S3_IRAM map(uint32_t address) { Guard g=s3_bus_enter();s3_write(0x600c5000+4*((READ_WINDOW&0x1ffffff)>>16),SOC_MMU_INVALID);int ok=Cache_Dbus_MMU_Set(SOC_MMU_ACCESS_FLASH,READ_WINDOW,address,64,1,0)==0;Cache_Invalidate_DCache_All();s3_bus_leave(g);return ok; }
int s3_flash_read(uint32_t address,void *output,size_t size,int decrypt) {
    if(address>FLASH_SIZE || size>FLASH_SIZE-address || (size && !output)) return 0;uint8_t *out=output;uint32_t buffer[256];unsigned used=0;int ok=1;while(size) { unsigned n=size>sizeof(buffer)?sizeof(buffer):size;
        if(decrypt) { uint32_t page=address&~65535u;if(n>65536u-(address&65535u)) n=65536u-(address&65535u);if(mapped!=page) { mapped=UINT32_MAX;if(!map(page)) return 0;mapped=page; }const volatile uint8_t *input=(const volatile uint8_t *)(READ_WINDOW+(address&65535u));for(unsigned i=0;i<n;i++) out[i]=input[i]; }
        else { unsigned skip=address&3,aligned=(n+skip+3)&~3u;if(aligned>sizeof(buffer)) { n=sizeof(buffer)-skip;aligned=sizeof(buffer); }if(aligned>used) used=aligned;if(!raw_read(address&~3u,buffer,aligned)) { ok=0;break; }memcpy(out,(uint8_t *)buffer+skip,n); }address+=n;out+=n;size-=n;
    }volatile uint32_t *p=buffer;for(unsigned i=0;i<used/sizeof(*buffer);i++) p[i]=0;return ok;
}
static int S3_IRAM program(uint32_t address,uint32_t *data,unsigned n,int encrypt) { Guard g=s3_bus_enter();int ok=esp_rom_spiflash_unlock()==0;if(ok) ok=(encrypt?esp_rom_spiflash_write_encrypted(address,data,n):esp_rom_spiflash_write(address,data,n))==0;Cache_Invalidate_DCache_All();s3_bus_leave(g);mapped=UINT32_MAX;return ok; }
int s3_flash_write(uint32_t address,const void *input,size_t size,int encrypt) {
    unsigned alignment=encrypt?16:4;if(address>FLASH_SIZE || size>FLASH_SIZE-address || address%alignment || size%alignment || (size && !input)) return 0;uint32_t data[64];const uint8_t *p=input;while(size) { unsigned n=size>sizeof(data)?sizeof(data):size;memcpy(data,p,n);forget_erased(address);forget_erased(address+n-1);if(!program(address,data,n,encrypt)) { volatile uint32_t *v=data;for(unsigned i=0;i<64;i++) v[i]=0;return 0; }address+=n;p+=n;size-=n;s3_watchdog_feed(); }volatile uint32_t *v=data;for(unsigned i=0;i<64;i++) v[i]=0;return 1;
}
static int S3_IRAM erase(uint32_t address) { Guard g=s3_bus_enter();int ok=esp_rom_spiflash_unlock()==0 && esp_rom_spiflash_erase_sector(address/4096)==0;Cache_Invalidate_DCache_All();s3_bus_leave(g);mapped=UINT32_MAX;return ok; }
int s3_flash_erase(uint32_t address,size_t size) { if(address>FLASH_SIZE || size>FLASH_SIZE-address || (address&4095) || (size&4095)) return 0;while(size) { unsigned sector=address/4096;uint8_t mask=1u<<(sector%8);if(!(erased_sectors[sector/8]&mask)) { if(!erase(address)) return 0;erased_sectors[sector/8]|=mask; }address+=4096;size-=4096;s3_watchdog_feed(); }return 1; }
