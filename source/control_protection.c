/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "runtime.h"
#include "mmio.h"
#include "rom_api.h"
#include "soc/interrupts.h"
int s3_control_protect(void) {
    uintptr_t base=S3_PMS;uint32_t state=s3_irq_save(),value[8];if((s3_read(base+0x124)&1) || (s3_read(base+0x1b8)&1) || (s3_read(base+0x2a8)&1) || (s3_read(base+0xb0)&1)) { s3_irq_restore(state);return 0; }
    for(unsigned i=0;i<15;i++) if(s3_read(base+0x38+8*i)&1) { s3_irq_restore(state);return 0; }
    for(unsigned i=0;i<8;i++) value[i]=s3_read(base+0x128+4*i);
    value[0]&=~((3u<<28)|(3u<<30));
    value[1]&=~((3u<<4)|(3u<<6)|(3u<<12)|(3u<<16)|(3u<<24)|(3u<<28));
    value[2]&=~(0x3ffffu&~(3u<<4));
    value[3]&=~((3u<<0)|(3u<<6)|(3u<<10)|(3u<<30));
    for(unsigned i=4;i<8;i++) value[i]=0;
    for(unsigned i=0;i<8;i++) s3_write(base+0x128+4*i,value[i]);
    for(unsigned i=0;i<15;i++) { s3_write(base+0x3c+8*i,0);if(s3_read(base+0x3c+8*i)!=0) { s3_irq_restore(state);return 0; }s3_write(base+0x38+8*i,1);if(s3_read(base+0x38+8*i)!=1) { s3_irq_restore(state);return 0; } }
    intr_matrix_set(0,ETS_DMA_APBPERI_PMS_INTR_SOURCE,3);s3_write(base+0xb4,1);s3_write(base+0xb4,2);s3_write(base+0xb0,1);if(s3_read(base+0xb4)!=2 || s3_read(base+0xb0)!=1) { s3_irq_restore(state);return 0; }
    for(unsigned i=0;i<3;i++) s3_write(base+0x2ac+4*i,0);
    for(unsigned i=0;i<3;i++) if(s3_read(base+0x2ac+4*i)!=0) { s3_irq_restore(state);return 0; }
    s3_write(base+0x2a8,1);if(s3_read(base+0x2a8)!=1) { s3_irq_restore(state);return 0; }
    /* VECBASE stores a 1 KiB-aligned address; the override contains bits 31:10. */
    s3_write(base+0x1bc,1);s3_write(base+0x1c0,(3u<<22)|(0x40000000u>>10));s3_write(base+0x1c4,0x40000000u>>10);
    int ok=s3_read(base+0x1bc)==1 && s3_read(base+0x1c0)==((3u<<22)|(0x40000000u>>10)) && s3_read(base+0x1c4)==(0x40000000u>>10);for(unsigned i=0;i<8;i++) ok=ok && s3_read(base+0x128+4*i)==value[i];if(ok) { s3_write(base+0x1b8,1);ok=s3_read(base+0x1b8)==1; }s3_irq_restore(state);return ok;
}
