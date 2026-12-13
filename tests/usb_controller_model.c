/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "usb_dwc2_common.h"
#include <setjmp.h>
#include <string.h>
static dwc2_regs_t registers;
static jmp_buf panic_return;
static unsigned clock_value,automatic;
uint64_t s3_time_us(void) { if(automatic) { registers.grstctl|=GRSTCTL_AHBIDL;if(registers.grstctl&GRSTCTL_CSRST) registers.grstctl=(registers.grstctl&~GRSTCTL_CSRST)|GRSTCTL_CSRST_DONE|GRSTCTL_AHBIDL;registers.grstctl&=~(GRSTCTL_TXFFLSH_Msk|GRSTCTL_RXFFLSH_Msk); }return ++clock_value; }
void s3_panic(void) { longjmp(panic_return,1); }
int model_controller_init(unsigned mode) { memset(&registers,0,sizeof(registers));clock_value=0;automatic=mode!=1;registers.gsnpsid=mode==2?0:DWC2_OTG_ID|0x280a;registers.grstctl=mode==1?0:GRSTCTL_AHBIDL;registers.gahbcfg=GAHBCFG_GINT;if(setjmp(panic_return)) return -1;return dwc2_core_init(&registers); }
unsigned model_controller_value(unsigned i) { unsigned values[]={registers.gusbcfg,registers.gahbcfg,registers.gintmsk,registers.grstctl,registers.pcgcctl};return i<5?values[i]:0; }
int model_controller_stop(void) { if(setjmp(panic_return)) return 0;dfifo_flush_tx(&registers,0);dfifo_flush_rx(&registers);dwc2_core_deinit(&registers);return 1; }

#include "usb_fifo_io.h"
uint32_t model_fifo_write(const uint8_t *data,unsigned size) { volatile uint32_t fifo=0xa5a5a5a5;usb_fifo_write(&fifo,data,size);return fifo; }
void model_fifo_read(uint8_t *data,unsigned size) { const volatile uint32_t fifo=0x78563412;usb_fifo_read(&fifo,data,size); }
