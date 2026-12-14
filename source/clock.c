/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "runtime.h"
#include "rom_api.h"
#include "flash_bus.h"
#include "mmio.h"
#include "hal/clk_tree_ll.h"
#include "hal/regi2c_ctrl_ll.h"
#include "hal/efuse_ll.h"
#include "soc/regi2c_dig_reg.h"
#include "soc/regi2c_ulp.h"
#include "soc/regi2c_lp_bias.h"
#include "soc/extmem_reg.h"
#include "soc/spi_mem_reg.h"
#include "soc/sens_reg.h"
#include "soc/rtc_cntl_reg.h"
#include "soc/system_reg.h"
#include "soc/syscon_reg.h"
unsigned s3_cpu_mhz(void) { uint32_t source=(s3_read(S3_SYSTEM+0x60)>>10)&3;if(!source) return 40/((s3_read(S3_SYSTEM+0x60)&1023)+1);if(source!=1) return 0;unsigned sel=s3_read(S3_SYSTEM+0x10)&3;return sel==0?80:sel==1?160:sel==2 && (s3_read(S3_SYSTEM+0x10)&4)?240:0; }
static unsigned dig_low=27,dig_high=28,rtc_low=27,rtc_high=28,ready;
static int signed_field(unsigned value,unsigned bits) { unsigned sign=1u<<(bits-1);return value&sign?-(int)(value&(sign-1)):value; }
static unsigned rtc_bias(unsigned dig) { int kr=198+signed_field(efuse_ll_get_k_rtc_ldo(),7),kd=211+signed_field(efuse_ll_get_k_dig_ldo(),7),vr=10181+signed_field(efuse_ll_get_v_rtc_dbias20(),8)*20,vd=10841+signed_field(efuse_ll_get_v_dig_dbias20(),8)*20;unsigned r;for(r=15;r<31;r++) if(vr+kr*((int)r-20)>=vd+kd*((int)dig-20)-250) break;return r; }
static void calibrate(void) { unsigned major=efuse_ll_get_blk_version_major(),minor=efuse_ll_get_blk_version_minor(),hvt=efuse_ll_get_dig_dbias_hvt();if(!((major<=1 && minor==1) || major>1 || (major==1 && minor>=2)) || !hvt) return;int kd=211+signed_field(efuse_ll_get_k_dig_ldo(),7),vd=10841+signed_field(efuse_ll_get_v_dig_dbias20(),8)*20;unsigned ceiling;for(ceiling=15;ceiling<31;ceiling++) if(vd+kd*((int)ceiling-20)>=13000) break;dig_high=hvt+3<ceiling?hvt+3:ceiling;dig_low=hvt+2<ceiling?hvt+2:ceiling;rtc_low=rtc_bias(dig_low);rtc_high=rtc_bias(dig_high); }
static void S3_IRAM bandgap_init(void) {
    REGI2C_WRITE_MASK(I2C_DIG_REG,I2C_DIG_REG_XPD_RTC_REG,0);REGI2C_WRITE_MASK(I2C_DIG_REG,I2C_DIG_REG_XPD_DIG_REG,0);REG_CLR_BIT(RTC_CNTL_ANA_CONF_REG,RTC_CNTL_PVTMON_PU|RTC_CNTL_I2C_RESET_POR_FORCE_PD);
    if(efuse_ll_get_blk_version_major()==1) { REGI2C_WRITE_MASK(I2C_ULP,I2C_ULP_EXT_CODE,efuse_ll_get_ocode());REGI2C_WRITE_MASK(I2C_ULP,I2C_ULP_IR_FORCE_CODE,1); }
    else { clk_ll_bbpll_disable();REGI2C_WRITE_MASK(I2C_ULP,I2C_ULP_IR_FORCE_CODE,0);REGI2C_WRITE_MASK(I2C_ULP,I2C_ULP_IR_RESETB,0);REGI2C_WRITE_MASK(I2C_ULP,I2C_ULP_IR_RESETB,1);uint64_t deadline=s3_time_us()+10000;while(!(REGI2C_READ_MASK(I2C_ULP,I2C_ULP_O_DONE_FLAG) && REGI2C_READ_MASK(I2C_ULP,I2C_ULP_BG_O_DONE_FLAG))) if(s3_time_us()>=deadline) break; }
}
static void S3_IRAM voltage(unsigned mhz) { REGI2C_WRITE_MASK(I2C_DIG_REG,I2C_DIG_REG_EXT_RTC_DREG,mhz==240?rtc_high:rtc_low);REGI2C_WRITE_MASK(I2C_DIG_REG,I2C_DIG_REG_EXT_DIG_DREG,mhz==240?dig_high:dig_low);ets_delay_us(40); }
int S3_IRAM s3_cpu_set_mhz(unsigned mhz) { if(!ready || (mhz!=80 && mhz!=160 && mhz!=240)) return 0;unsigned previous=s3_cpu_mhz();if(mhz==previous) return 1;uint32_t state=s3_irq_save(),glitch=REG_READ(RTC_CNTL_ANA_CONF_REG)&RTC_CNTL_GLITCH_RST_EN;REG_CLR_BIT(RTC_CNTL_ANA_CONF_REG,RTC_CNTL_GLITCH_RST_EN);if(mhz>previous) { if(mhz==240) voltage(mhz);REG_SET_FIELD(RTC_CNTL_DATE_REG,RTC_CNTL_SLAVE_PD,7u>>(mhz/80)); }clk_ll_cpu_set_freq_mhz_from_pll(mhz);ets_update_cpu_frequency(mhz);if(mhz<previous) { if(previous==240) voltage(mhz);REG_SET_FIELD(RTC_CNTL_DATE_REG,RTC_CNTL_SLAVE_PD,7u>>(mhz/80)); }if(glitch) REG_SET_BIT(RTC_CNTL_ANA_CONF_REG,RTC_CNTL_GLITCH_RST_EN);s3_irq_restore(state);return s3_cpu_mhz()==mhz; }
static void S3_IRAM gate_unused(void) {
    uint32_t common=SYSTEM_I2S0_CLK_EN|SYSTEM_I2S1_CLK_EN|SYSTEM_UART_CLK_EN|SYSTEM_UART1_CLK_EN|SYSTEM_SPI2_CLK_EN|SYSTEM_SPI3_CLK_EN|SYSTEM_SPI4_CLK_EN|SYSTEM_I2C_EXT0_CLK_EN|SYSTEM_I2C_EXT1_CLK_EN|SYSTEM_UHCI0_CLK_EN|SYSTEM_UHCI1_CLK_EN|SYSTEM_RMT_CLK_EN|SYSTEM_PCNT_CLK_EN|SYSTEM_LEDC_CLK_EN|SYSTEM_TIMERGROUP1_CLK_EN|SYSTEM_PWM0_CLK_EN|SYSTEM_PWM1_CLK_EN|SYSTEM_PWM2_CLK_EN|SYSTEM_PWM3_CLK_EN|SYSTEM_TWAI_CLK_EN|SYSTEM_SPI2_DMA_CLK_EN|SYSTEM_SPI3_DMA_CLK_EN;
    REG_CLR_BIT(SYSTEM_PERIP_CLK_EN0_REG,common);REG_SET_BIT(SYSTEM_PERIP_RST_EN0_REG,common);uint32_t crypto=SYSTEM_CRYPTO_AES_CLK_EN|SYSTEM_CRYPTO_SHA_CLK_EN|SYSTEM_CRYPTO_RSA_CLK_EN|SYSTEM_CRYPTO_HMAC_CLK_EN|SYSTEM_CRYPTO_DS_CLK_EN;REG_CLR_BIT(SYSTEM_PERIP_CLK_EN1_REG,crypto|SYSTEM_UART2_CLK_EN|SYSTEM_USB_DEVICE_CLK_EN);REG_SET_BIT(SYSTEM_PERIP_RST_EN1_REG,crypto|SYSTEM_UART2_CLK_EN);REG_CLR_BIT(SYSTEM_WIFI_CLK_EN_REG,SYSTEM_WIFI_CLK_WIFI_EN|SYSTEM_WIFI_CLK_BT_EN_M|SYSTEM_WIFI_CLK_I2C_CLK_EN|SYSTEM_WIFI_CLK_UNUSED_BIT12|SYSTEM_WIFI_CLK_SDIO_HOST_EN|SYSTEM_WIFI_CLK_RNG_EN);REG_CLR_BIT(RTC_CNTL_DIG_PWC_REG,RTC_CNTL_WIFI_FORCE_PU|RTC_CNTL_BT_FORCE_PU);REG_CLR_BIT(RTC_CNTL_DIG_ISO_REG,RTC_CNTL_WIFI_FORCE_NOISO|RTC_CNTL_BT_FORCE_NOISO);REG_SET_BIT(RTC_CNTL_DIG_ISO_REG,RTC_CNTL_WIFI_FORCE_ISO);REG_SET_BIT(RTC_CNTL_DIG_PWC_REG,RTC_CNTL_WIFI_FORCE_PD);REG_CLR_BIT(SYSTEM_CPU_PER_CONF_REG,SYSTEM_CPU_WAIT_MODE_FORCE_ON);REG_CLR_BIT(RTC_CNTL_CLK_CONF_REG,RTC_CNTL_DIG_CLK8M_EN|RTC_CNTL_CK8M_FORCE_PU);
    REG_WRITE(SYSCON_CLKGATE_FORCE_ON_REG,0);REG_CLR_BIT(EXTMEM_CACHE_MMU_POWER_CTRL_REG,EXTMEM_CACHE_MMU_MEM_FORCE_ON);REG_CLR_BIT(EXTMEM_DCACHE_TAG_POWER_CTRL_REG,EXTMEM_DCACHE_TAG_MEM_FORCE_ON);REG_CLR_BIT(EXTMEM_ICACHE_TAG_POWER_CTRL_REG,EXTMEM_ICACHE_TAG_MEM_FORCE_ON);REG_CLR_BIT(SPI_MEM_CLOCK_GATE_REG(0),SPI_MEM_CLK_EN);REG_CLR_BIT(SPI_MEM_CLOCK_GATE_REG(1),SPI_MEM_CLK_EN);
    REG_CLR_BIT(RTC_CNTL_REG,RTC_CNTL_REGULATOR_FORCE_PU|RTC_CNTL_DBOOST_FORCE_PU);REG_SET_BIT(RTC_CNTL_REG,RTC_CNTL_DBOOST_FORCE_PD);REG_CLR_BIT(RTC_CNTL_PWC_REG,RTC_CNTL_FORCE_PU);REG_CLR_BIT(RTC_CNTL_OPTIONS0_REG,RTC_CNTL_XTL_FORCE_PU|RTC_CNTL_BBPLL_FORCE_PU|RTC_CNTL_BBPLL_I2C_FORCE_PU|RTC_CNTL_BB_I2C_FORCE_PU);
    REG_CLR_BIT(SENS_SAR_PERI_CLK_GATE_CONF_REG,SENS_SARADC_CLK_EN);REG_SET_FIELD(SENS_SAR_POWER_XPD_SAR_REG,SENS_FORCE_XPD_SAR,2);REG_CLR_BIT(SYSTEM_PERIP_CLK_EN0_REG,SYSTEM_APB_SARADC_CLK_EN);REG_SET_BIT(SYSTEM_PERIP_RST_EN0_REG,SYSTEM_APB_SARADC_RST);
}
int S3_IRAM s3_clock_init(void) {
    calibrate();S3BusGuard guard=s3_bus_enter();REG_CLR_BIT(RTC_CNTL_ANA_CONF_REG,RTC_CNTL_GLITCH_RST_EN);
    clk_ll_cpu_set_divider(1);clk_ll_cpu_set_src(SOC_CPU_CLK_SRC_XTAL);ets_update_cpu_frequency(40);bandgap_init();
    clk_ll_bbpll_enable();regi2c_ctrl_ll_i2c_bbpll_enable();clk_ll_bbpll_set_freq_mhz(480);regi2c_ctrl_ll_bbpll_calibration_start();clk_ll_bbpll_set_config(480,40);
    uint64_t deadline=s3_time_us()+10000;while(!regi2c_ctrl_ll_bbpll_calibration_is_done()) if(s3_time_us()>=deadline) s3_panic();ets_delay_us(10);regi2c_ctrl_ll_bbpll_calibration_stop();
    voltage(80);REG_SET_FIELD(RTC_CNTL_DATE_REG,RTC_CNTL_SLAVE_PD,7u>>1);clk_ll_cpu_set_freq_mhz_from_pll(80);clk_ll_cpu_set_src(SOC_CPU_CLK_SRC_PLL);ets_update_cpu_frequency(80);
    gate_unused();s3_bus_leave(guard);ready=1;REG_SET_BIT(RTC_CNTL_ANA_CONF_REG,RTC_CNTL_GLITCH_RST_EN);return s3_cpu_mhz()==80;
}
