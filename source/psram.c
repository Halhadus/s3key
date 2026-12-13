/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "runtime.h"
#include "rom_api.h"
#include "mmio.h"
#include "flash_bus.h"
#include "hal/psram_ctrlr_ll.h"
#include "hal/mspi_ll.h"
#include "soc/io_mux_reg.h"
#include "soc/ext_mem_defs.h"
#include "esp_rom_spiflash.h"
static void S3_IRAM command(unsigned quad,unsigned opcode,unsigned address_bits,void *rx,unsigned bits) { esp_rom_spiflash_read_mode_t mode=quad?ESP_ROM_SPIFLASH_QIO_MODE:ESP_ROM_SPIFLASH_SLOWRD_MODE;esp_rom_spi_set_op_mode(1,mode);psram_ctrlr_ll_enable_quad_command(1,quad);psram_ctrlr_ll_common_transaction_base(1,mode,opcode,8,0,address_bits,0,0,0,rx,bits,PSRAM_LL_CS_SEL,false); }
static int S3_IRAM initialize(void) {
    S3BusGuard guard=s3_bus_enter();uint32_t saved[11];for(unsigned i=0;i<11;i++) saved[i]=s3_read(0x60002004+4*i);SPIMEM1.misc.cs0_dis=1;SPIMEM1.misc.cs1_dis=0;mspi_timing_ll_set_flash_clock(1,4);command(1,0xf5,0,0,0);uint32_t id=0;command(0,0x9f,24,&id,24);if(((id>>8)&255)!=0x5d) command(0,0x9f,24,&id,24);int ok=((id>>8)&255)==0x5d && ((id>>21)&7)==0;
    if(ok) { command(0,0x66,0,0,0);command(0,0x99,0,0,0);ets_delay_us(50);command(0,0x35,0,0,0);psram_ctrlr_ll_set_cs_hold(0,1);psram_ctrlr_ll_set_cs_setup(0,1);psram_ctrlr_ll_set_read_mode(0,PSRAM_HAL_CMD_QPI);psram_ctrlr_ll_set_wr_cmd(0,8,0x38);psram_ctrlr_ll_set_rd_cmd(0,8,0xeb);psram_ctrlr_ll_set_addr_bitlen(0,24);psram_ctrlr_ll_set_rd_dummy(0,6);psram_ctrlr_ll_set_cs_pin(0,PSRAM_LL_CS_ID_1);mspi_timing_ll_set_psram_clock(0,1);ok=Cache_Dbus_MMU_Set(SOC_MMU_ACCESS_SPIRAM,0x3c800000,0,64,32,0)==0; }
    for(unsigned i=0;i<11;i++) s3_write(0x60002004+4*i,saved[i]);Cache_Invalidate_DCache_All();s3_bus_leave(guard);return ok;
}
unsigned s3_psram_init(void) {
    s3_change(S3_IOMUX+4+4*26,7u<<12,0);esp_rom_spiflash_select_qio_pins(28,0);if(!initialize()) return 0;volatile uint32_t *ram=(volatile uint32_t *)0x3c800000;const unsigned words=2097152/4;
    for(unsigned i=0;i<words;i++) { ram[i]=0x28764468u^i;if(!(i&4095)) s3_watchdog_feed(); }uint32_t irq=s3_irq_save();Cache_WriteBack_All();Cache_Invalidate_DCache_All();s3_irq_restore(irq);for(unsigned i=0;i<words;i++) { if(ram[i]!=(0x28764468u^i)) return 0;ram[i]=0;if(!(i&4095)) s3_watchdog_feed(); }irq=s3_irq_save();Cache_WriteBack_All();s3_irq_restore(irq);return words*4;
}
