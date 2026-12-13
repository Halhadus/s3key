/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "runtime.h"
#include "rom_api.h"
#include "mmio.h"
#include "boot_uart.h"
static struct { S3Interrupt handler;void *argument; } interrupts[4];
uint32_t S3_IRAM s3_irq_save(void) { uint32_t state;__asm__ volatile("rsil %0, 5":"=a"(state)::"memory");return state; }
void S3_IRAM s3_irq_restore(uint32_t state) { __asm__ volatile("wsr %0, ps; rsync"::"a"(state):"memory"); }
static void S3_IRAM dispatch(void *argument) { unsigned n=(uintptr_t)argument;if(n<4 && interrupts[n].handler) interrupts[n].handler(interrupts[n].argument);else s3_panic(); }
int s3_irq_attach(unsigned source,unsigned number,S3Interrupt handler,void *argument) {
    if(source>=99 || (number!=1 && number!=2 && number!=3) || !handler || interrupts[number].handler) return 0;uint32_t state=s3_irq_save();interrupts[number].handler=handler;interrupts[number].argument=argument;ets_isr_attach(number,dispatch,(void *)(uintptr_t)number);intr_matrix_set(0,source,number);s3_irq_restore(state);return 1;
}
void S3_IRAM s3_irq_enable(unsigned number,int enabled) { if(number>=32) s3_panic();if(enabled) ets_isr_unmask(1u<<number);else ets_isr_mask(1u<<number); }
static void S3_IRAM timer_interrupt(void *unused) { (void)unused;s3_write(S3_SYSTIMER+0x6c,1);s3_change(S3_SYSTIMER,1u<<24,0); }
uint64_t S3_IRAM s3_time_us(void) { s3_change(S3_SYSTIMER+4,1u<<30,1u<<30);unsigned budget=10000;while(!(s3_read(S3_SYSTIMER+4)&(1u<<29))) if(!--budget) s3_panic();return (((uint64_t)(s3_read(S3_SYSTIMER+0x40)&0xfffff)<<32)|s3_read(S3_SYSTIMER+0x44))/16; }
void s3_delay_us(uint32_t us) { while(us) { unsigned n=us>10000?10000:us;ets_delay_us(n);s3_watchdog_feed();us-=n; } }
__attribute__((weak)) int s3_io_pending(void) { return 0; }
void s3_wait(uint32_t ms) {
    if(!ms) return;uint32_t state=s3_irq_save();if(s3_io_pending()) { s3_irq_restore(state);return; }uint64_t when=(s3_time_us()+(uint64_t)(ms>5000?5000:ms)*1000)*16;s3_change(S3_SYSTIMER,1u<<24,0);s3_write(S3_SYSTIMER+0x34,0);s3_write(S3_SYSTIMER+0x1c,(uint32_t)(when>>32)&0xfffff);s3_write(S3_SYSTIMER+0x20,(uint32_t)when);s3_write(S3_SYSTIMER+0x50,1);s3_write(S3_SYSTIMER+0x6c,1);s3_change(S3_SYSTIMER,1u<<24,1u<<24);if(!s3_io_pending()) __asm__ volatile("waiti 0" ::: "memory");s3_irq_restore(state);s3_watchdog_feed();
}
void s3_runtime_init(void) {
    s3_change(S3_SYSTEM,7,5);
    s3_change(S3_SYSTEM+0x18,1u<<29,1u<<29);s3_change(S3_SYSTEM+0x20,1u<<29,0);s3_change(S3_SYSTIMER,(1u<<31)|(1u<<30)|(3u<<27),(1u<<31)|(1u<<30));s3_write(S3_SYSTIMER+0x6c,7);s3_write(S3_SYSTIMER+0x64,1);if(!s3_irq_attach(57,1,timer_interrupt,0)) s3_panic();s3_irq_enable(1,1);
}
void S3_IRAM s3_reset(void) { s3_irq_save();software_reset();for(;;) {} }
void S3_IRAM s3_panic(void) { static char message[]="app: panic pc=0x%08x\r\n";s3_irq_save();boot_uart_report(message,(uint32_t)__builtin_return_address(0));s3_reset(); }
