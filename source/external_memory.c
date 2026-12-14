/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "runtime.h"
#include "rom_api.h"
#include "mmio.h"
#include "flash_bus.h"
#include "layout.h"
#include "soc/interrupts.h"
enum { CACHE_EXECUTE=1,CACHE_READ=2,CACHE_WRITE=4,SPI_READ=64,SPI_WRITE=128 };
static uint32_t S3_IRAM permission_word(unsigned index) { return index<3?SPI_READ|SPI_WRITE|CACHE_READ|(index==1?CACHE_EXECUTE:0):0; }
static uint32_t S3_IRAM region_start(unsigned index) { return index==1?APP_BASE:index==2?STORE_BASE:0; }
static uint32_t S3_IRAM region_pages(unsigned index) { return index==0?APP_BASE>>16:index==1?(STORE_BASE-APP_BASE)>>16:index==2?(FLASH_BYTES-STORE_BASE)>>16:0; }
int S3_IRAM s3_external_memory_protect(void) {
    S3BusGuard guard=s3_bus_enter();int ok=!(s3_read(S3_SYSCON+0x20)&1);
    if(ok) {
        for(unsigned i=0;i<4;i++) { s3_write(S3_SYSCON+0x48+4*i,0);s3_write(S3_SYSCON+0x78+4*i,0); }
        s3_change(S3_SYSCON+0x24,1,0);
        for(unsigned i=0;i<4;i++) {
            s3_write(S3_SYSCON+0x28+4*i,permission_word(i));s3_write(S3_SYSCON+0x38+4*i,region_start(i));s3_write(S3_SYSCON+0x48+4*i,region_pages(i));
            s3_write(S3_SYSCON+0x58+4*i,i?0:SPI_READ|SPI_WRITE|CACHE_READ|CACHE_WRITE);s3_write(S3_SYSCON+0x68+4*i,0);s3_write(S3_SYSCON+0x78+4*i,i?0:32);
        }
        ok=!(s3_read(S3_SYSCON+0x24)&1);
        for(unsigned i=0;i<4;i++) ok=ok && s3_read(S3_SYSCON+0x28+4*i)==permission_word(i) && s3_read(S3_SYSCON+0x38+4*i)==(region_start(i)) && s3_read(S3_SYSCON+0x48+4*i)==(region_pages(i)) && s3_read(S3_SYSCON+0x58+4*i)==(i?0:SPI_READ|SPI_WRITE|CACHE_READ|CACHE_WRITE) && !s3_read(S3_SYSCON+0x68+4*i) && s3_read(S3_SYSCON+0x78+4*i)==(i?0:32);
        if(ok) { s3_write(S3_SYSCON+0x20,1);ok=!!(s3_read(S3_SYSCON+0x20)&1); }
    }
    s3_bus_leave(guard);
    if(ok) {
        uint32_t state=s3_irq_save();s3_write(S3_SYSCON+0x88,2);s3_write(S3_EXTMEM+0xe0,0x3f);s3_write(S3_EXTMEM+0xec,0x1f);
        intr_matrix_set(0,ETS_SPI_MEM_REJECT_CACHE_INTR_SOURCE,3);intr_matrix_set(0,ETS_CACHE_IA_INTR_SOURCE,3);intr_matrix_set(0,ETS_CACHE_CORE0_ACS_INTR_SOURCE,3);
        s3_change(S3_EXTMEM+0xdc,0x3f,0x3f);s3_change(S3_EXTMEM+0xe8,0x1f,0x1f);s3_irq_restore(state);
    }
    return ok;
}
