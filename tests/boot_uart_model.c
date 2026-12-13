/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _GNU_SOURCE
#include "boot_uart.h"
#include <assert.h>
#include <string.h>
#include <sys/mman.h>
uart_dev_t UART0,UART1,UART2;
int main(int argc,char **argv) {
    assert(argc==2);assert(mmap((void *)0x60000000,0x100000,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0)==(void *)0x60000000);
    int gated=!strcmp(argv[1],"gated"),full=!strcmp(argv[1],"full");REG_WRITE(SYSTEM_PERIP_CLK_EN0_REG,gated?0:SYSTEM_UART_CLK_EN);REG_WRITE(SYSTEM_PERIP_RST_EN0_REG,gated?SYSTEM_UART_RST:0);UART0.clk_conf.rst_core=gated;UART0.status.txfifo_cnt=full?UART_LL_FIFO_DEF_LEN:0;UART0.fifo.val=0xa5;
    if(!strcmp(argv[1],"hex")) { for(unsigned digit=0;digit<16;digit++) { boot_uart_report("%08x",0x12345670|digit);assert(UART0.fifo.val==(unsigned char)"0123456789abcdef"[digit]); }return 0; }
    boot_uart_report("Q",0);assert(REG_READ(SYSTEM_PERIP_CLK_EN0_REG)&SYSTEM_UART_CLK_EN);assert(!(REG_READ(SYSTEM_PERIP_RST_EN0_REG)&SYSTEM_UART_RST));assert(!UART0.clk_conf.rst_core);assert(UART0.clk_conf.sclk_sel==3);assert(UART0.clkdiv.clkdiv==347);assert(UART0.clkdiv.clkdiv_frag==3);assert(UART0.fifo.val==(full?0xa5:'Q'));return 0;
}
