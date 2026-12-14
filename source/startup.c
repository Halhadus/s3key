/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "runtime.h"
#include "mmio.h"
#include "image.h"
#include "rom_api.h"
#include "release.h"
#include "boot_uart.h"
#include <errno.h>
#include <stdlib.h>
extern uint8_t __bss_start[],__bss_end[],__heap_start[],__heap_end[],__stack_guard_start[],__stack_bottom[];
extern void app_main(void);
extern void *_xtos_set_exception_handler(unsigned,void *);
void S3_IRAM __attribute__((noinline)) s3_cache_init(void) { extern void rom_config_instruction_cache_mode(uint32_t,uint8_t,uint8_t);extern void rom_config_data_cache_mode(uint32_t,uint8_t,uint8_t);rom_config_instruction_cache_mode(32768,8,32);uint32_t saved=rom_Cache_Suspend_DCache();unsigned budget=1000000;while(((s3_read(0x600c4130)>>12)&4095)!=1) if(!--budget) s3_panic();rom_config_data_cache_mode(32768,4,32);Cache_Resume_DCache(saved); }
static void S3_IRAM exception(void *frame) { (void)frame;static char cause_message[]="app: exception=0x%08x\r\n",pc_message[]="app: exception pc=0x%08x\r\n",address_message[]="app: exception address=0x%08x\r\n";uint32_t cause,pc,address;__asm__ volatile("rsr %0, exccause; rsr %1, epc1; rsr %2, excvaddr":"=a"(cause),"=a"(pc),"=a"(address));boot_uart_report(cause_message,cause);boot_uart_report(pc_message,pc);boot_uart_report(address_message,address);s3_panic(); }
uintptr_t __stack_chk_guard=0x28764468;
void S3_IRAM __stack_chk_fail(void) { s3_panic(); }
const ImageDescription s3_description __attribute__((section(".app_description"),used))={.magic=0xabcd5432,.version=VERSION,.project="s3key",.remaining={[98]=255,[99]=255,[100]=16}};
uint32_t s3_image_address(void) { uintptr_t virtual=(uintptr_t)&s3_description;uint32_t entry=s3_read(0x600c5000+4*((virtual&0x1ffffff)>>16));if(entry&0xc000) return 0;uint32_t physical=(entry&0x3fff)*65536+(virtual&65535);return physical>=32?physical-32:0; }
void S3_IRAM __attribute__((noreturn,no_stack_protector)) s3_start(void) {
    s3_cache_init();for(uint8_t *p=__bss_start;p<__bss_end;p++) *p=0;
    for(unsigned i=0;i<64;i++) if(i!=4) _xtos_set_exception_handler(i,(void *)exception);
    s3_heap_init(__heap_start,(size_t)(__heap_end-__heap_start));s3_runtime_init();s3_watchdog_init();
    if(!s3_clock_init()) s3_panic();
    uint32_t guard;if(!s3_entropy(&guard,sizeof(guard)) || !guard || guard==UINT32_MAX) s3_panic();__stack_chk_guard=guard;
    if(!s3_memory_protect(__stack_guard_start,__stack_bottom)) s3_panic();app_main();s3_panic();
}
void *malloc(size_t size) { return s3_alloc(size); }
void free(void *p) { s3_free(p); }
void *calloc(size_t n,size_t size) { return s3_calloc(n,size); }
void *realloc(void *p,size_t size) { return s3_realloc(p,size); }
void S3_IRAM abort(void) { s3_panic(); }
