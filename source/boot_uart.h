/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "esp_rom_sys.h"
#include "esp_rom_uart.h"
#include "soc/system_reg.h"
#include "soc/io_mux_reg.h"
#include "soc/gpio_reg.h"
#include "hal/uart_ll.h"
static void __attribute__((noinline,section(".iram1"))) boot_uart_report(const char *format,uint32_t value) {
    uart_dev_t *uart=UART_LL_GET_HW(0);REG_SET_BIT(SYSTEM_PERIP_CLK_EN0_REG,SYSTEM_UART_CLK_EN);
    if(REG_READ(SYSTEM_PERIP_RST_EN0_REG)&SYSTEM_UART_RST) { REG_CLR_BIT(SYSTEM_PERIP_RST_EN0_REG,SYSTEM_UART_RST);uart->clk_conf.rst_core=1;REG_SET_BIT(SYSTEM_PERIP_RST_EN0_REG,SYSTEM_UART_RST);REG_CLR_BIT(SYSTEM_PERIP_RST_EN0_REG,SYSTEM_UART_RST);uart->clk_conf.rst_core=0; }
    REG_SET_FIELD(IO_MUX_GPIO43_REG,MCU_SEL,0);REG_WRITE(GPIO_ENABLE1_W1TS_REG,1u<<11);uart_ll_set_sclk(uart,(soc_module_clk_t)UART_SCLK_XTAL);uart_ll_set_baudrate(uart,115200,40000000);
    unsigned digits=0;
    while(*format || digits) {
        uint8_t byte;if(digits) { unsigned digit=(value>>(4*--digits))&15;byte=(uint8_t)('0'+digit+(digit>=10?39:0)); }else if(format[0]=='%' && format[1]=='0' && format[2]=='8' && format[3]=='x') { digits=8;format+=4;continue; }else byte=(uint8_t)*format++;
        unsigned budget=1000000;while(!uart_ll_get_txfifo_len(uart)) if(!--budget) return;uart_ll_write_txfifo(uart,&byte,1);
    }
    unsigned budget=1000000;while(!uart_ll_is_tx_idle(uart)) if(!--budget) return;
}
