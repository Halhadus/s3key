/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _GNU_SOURCE
#include "runtime.h"
#include "mmio.h"
#include "flash_bus.h"
#include "soc/system_struct.h"
#include "soc/sens_struct.h"
#include "soc/rtc_cntl_struct.h"
#include "soc/rmt_struct.h"
#include "soc/hwcrypto_reg.h"
#include "soc/regi2c_defs.h"
#include "soc/system_reg.h"
#include "soc/syscon_reg.h"
#include "soc/rtc_cntl_reg.h"
#include <sys/mman.h>
#include <setjmp.h>
#include <stdlib.h>
#include <string.h>
#include <openssl/aes.h>
#include <openssl/sha.h>
#include <openssl/bn.h>
static uint64_t now,temp_started,temp_settle;
static unsigned irq_state,resetting,clock_locked,crypto_failed,temp_raw,entropy_running,analog_writes,accelerator_services,accelerator_waits,accelerator_dirty,temp_available,ocode_ready,ocode_runs,ocode_pll_active,ocode_clock_unsafe;
static uint8_t analog[256][256],routes[128];
static jmp_buf reset_point;
extern int crypto_fault;
__asm__(".global __iram_end\n__iram_end = 0x40380000\n.global TIMERG0\nTIMERG0 = 0x6001f000");
static void aes(void) { uint32_t mode=*(uint32_t *)AES_MODE_REG;AES_KEY key;unsigned bits=(mode%4+2)*64;uint8_t result[16];if(mode&4) { AES_set_decrypt_key((void *)AES_KEY_BASE,bits,&key);AES_decrypt((void *)AES_TEXT_IN_BASE,result,&key); }else { AES_set_encrypt_key((void *)AES_KEY_BASE,bits,&key);AES_encrypt((void *)AES_TEXT_IN_BASE,result,&key); }memcpy((void *)AES_TEXT_OUT_BASE,result,16);memset(&key,0,sizeof(key)); }
static void sha(void) { unsigned mode=*(uint32_t *)SHA_MODE_REG;uint32_t *state=(void *)SHA_H_BASE;if(mode==0) { SHA_CTX c={0};c.h0=__builtin_bswap32(state[0]);c.h1=__builtin_bswap32(state[1]);c.h2=__builtin_bswap32(state[2]);c.h3=__builtin_bswap32(state[3]);c.h4=__builtin_bswap32(state[4]);SHA1_Transform(&c,(void *)SHA_TEXT_BASE);uint32_t h[5]={c.h0,c.h1,c.h2,c.h3,c.h4};for(unsigned i=0;i<5;i++) state[i]=__builtin_bswap32(h[i]); }else if(mode==2) { SHA256_CTX c={0};for(unsigned i=0;i<8;i++) c.h[i]=__builtin_bswap32(state[i]);SHA256_Transform(&c,(void *)SHA_TEXT_BASE);for(unsigned i=0;i<8;i++) state[i]=__builtin_bswap32(c.h[i]); }else if(mode==4) { SHA512_CTX c={0};for(unsigned i=0;i<8;i++) c.h[i]=(uint64_t)__builtin_bswap32(state[2*i])<<32|__builtin_bswap32(state[2*i+1]);SHA512_Transform(&c,(void *)SHA_TEXT_BASE);for(unsigned i=0;i<8;i++) { state[2*i]=__builtin_bswap32(c.h[i]>>32);state[2*i+1]=__builtin_bswap32(c.h[i]); } } }
static void rsa(int exp) { unsigned words=*(uint32_t *)RSA_LENGTH_REG+1;BN_CTX *ctx=BN_CTX_new();BIGNUM *x=BN_lebin2bn((void *)RSA_MEM_X_BLOCK_BASE,(exp?words:words/2)*4,0),*y=BN_lebin2bn((void *)(uintptr_t)(exp?RSA_MEM_Y_BLOCK_BASE:RSA_MEM_Z_BLOCK_BASE+words*2),(exp?words:words/2)*4,0),*z=BN_new();int ok=1;if(exp) { BIGNUM *m=BN_lebin2bn((void *)RSA_MEM_M_BLOCK_BASE,words*4,0),*rr=BN_lebin2bn((void *)RSA_MEM_Z_BLOCK_BASE,words*4,0),*expected=BN_new();BN_one(expected);BN_lshift(expected,expected,words*64);BN_mod(expected,expected,m,ctx);ok=BN_cmp(expected,rr)==0 && (uint32_t)(*(uint32_t *)RSA_M_DASH_REG**(uint32_t *)RSA_MEM_M_BLOCK_BASE+1)==0;ok=ok && (exp==2?BN_mod_mul(z,x,y,m,ctx):BN_mod_exp(z,x,y,m,ctx));BN_clear_free(expected);BN_clear_free(rr);BN_clear_free(m); }else ok=BN_mul(z,x,y,ctx);if(ok) BN_bn2lebinpad(z,(void *)RSA_MEM_Z_BLOCK_BASE,words*4);else crypto_failed=1;BN_clear_free(x);BN_clear_free(y);BN_clear_free(z);BN_CTX_free(ctx);*(uint32_t *)RSA_QUERY_INTERRUPT_REG=1; }
uint32_t s3_read(uintptr_t address) { if(address==0x6003507c) entropy_running=!!(REG_READ(SYSTEM_PERIP_CLK_EN0_REG)&SYSTEM_APB_SARADC_CLK_EN) && !(REG_READ(SYSTEM_PERIP_RST_EN0_REG)&SYSTEM_APB_SARADC_RST) && !!(REG_READ(RTC_CNTL_CLK_CONF_REG)&RTC_CNTL_DIG_CLK8M_EN) && !!(REG_READ(SYSTEM_WIFI_CLK_EN_REG)&SYSTEM_WIFI_CLK_RNG_EN) && SENS.sar_peri_clk_gate_conf.saradc_clk_en && SENS.sar_power_xpd_sar.force_xpd_sar==3;return *(volatile uint32_t *)address; }
void s3_write(uintptr_t address,uint32_t value) { *(volatile uint32_t *)address=value;if(address==AES_TRIGGER_REG && value) aes();if(address==SHA_CONTINUE_REG && value) sha();if(address==RSA_MODEXP_START_REG && value) rsa(1);if(address==RSA_MULT_START_REG && value) rsa(0);if(address==RSA_MODMULT_START_REG && value) rsa(2);if(address==RSA_CLEAR_INTERRUPT_REG) *(uint32_t *)RSA_QUERY_INTERRUPT_REG=0; }
void model_register_reset(void) { static unsigned mapped;if(!mapped) { if(mmap((void *)0x60000000,0x100000,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0)!=(void *)0x60000000) abort();mapped=1; }memset((void *)0x60000000,0,0x100000);memset(analog,0,sizeof(analog));memset(routes,0,sizeof(routes));now=irq_state=resetting=crypto_fault=crypto_failed=analog_writes=accelerator_services=accelerator_waits=accelerator_dirty=0;for(unsigned i=0;i<8;i++) *(uint32_t *)(uintptr_t)(0x600c1128+4*i)=UINT32_MAX;clock_locked=temp_available=ocode_ready=1;ocode_runs=ocode_pll_active=ocode_clock_unsafe=0;temp_started=temp_settle=0;temp_raw=100;*(uint32_t *)I2C_MST_ANA_CONF0_REG=I2C_MST_BBPLL_CAL_DONE;*(uint32_t *)RSA_QUERY_CLEAN_REG=1;SYSTEM.sysclk_conf.soc_clk_sel=1;SYSTEM.cpu_per_conf.pll_freq_sel=1; }
void model_register_lock(unsigned locked) { clock_locked=locked;*(uint32_t *)I2C_MST_ANA_CONF0_REG=locked?I2C_MST_BBPLL_CAL_DONE:0; }
int model_register_clock(void) { resetting=1;int ok=setjmp(reset_point)?0:s3_clock_init();resetting=0;return ok; }
unsigned model_register_crypto_failed(void) { return crypto_failed; }
uint32_t model_register_get(uint32_t address) { return *(uint32_t *)(uintptr_t)address; }
void model_register_set(uint32_t address,uint32_t value) { *(uint32_t *)(uintptr_t)address=value; }
unsigned model_register_analog(unsigned address,unsigned reg) { return analog[address][reg]; }
uint32_t s3_irq_save(void) { uint32_t old=irq_state;irq_state=5;return old; }
void s3_irq_restore(uint32_t old) { irq_state=old; }
int s3_irq_attach(unsigned source,unsigned number,S3Interrupt handler,void *arg) { (void)source;(void)number;(void)handler;(void)arg;return 1; }
void s3_irq_enable(unsigned number,int enabled) { (void)number;(void)enabled; }
void ets_isr_attach(int number,void (*handler)(void *),void *arg) { (void)number;(void)handler;(void)arg; }
void intr_matrix_set(int core,unsigned source,unsigned number) { if(core==0 && source<sizeof(routes)) routes[source]=number; }
unsigned model_register_route(unsigned source) { return source<sizeof(routes)?routes[source]:0; }
uint64_t s3_time_us(void) { now+=10;if(RMT.chnconf0[0].tx_start_chn) RMT.int_raw.val|=1;if(SENS.sar_tctrl.tsens_dump_out && temp_available) { temp_settle=now-temp_started;SENS.sar_tctrl.tsens_ready=1;SENS.sar_tctrl.tsens_out=temp_raw; }return now; }
void ets_delay_us(uint32_t us) { now+=us; }
void s3_delay_us(uint32_t us) { now+=us; }
void ets_update_cpu_frequency(uint32_t mhz) { (void)mhz; }

void transport_progress(void) { accelerator_services++;if(SYSTEM.perip_clk_en1.crypto_rsa_clk_en) accelerator_dirty++; }
unsigned model_accelerator_dirty(void) { return accelerator_dirty; }
unsigned model_accelerator_services(void) { return accelerator_services; }
unsigned model_accelerator_waits(void) { return accelerator_waits; }
void s3_wait(uint32_t ms) { accelerator_waits++;now+=(uint64_t)ms*1000; }
void s3_panic(void) { if(resetting) longjmp(reset_point,1);abort(); }
S3BusGuard s3_bus_enter(void) { S3BusGuard state={.interrupt=s3_irq_save()};return state; }
void s3_bus_leave(S3BusGuard state) { s3_irq_restore(state.interrupt); }
uint8_t esp_rom_regi2c_read(uint8_t block,uint8_t host,uint8_t reg) { (void)host;return analog[block][reg]; }
uint8_t esp_rom_regi2c_read_mask(uint8_t block,uint8_t host,uint8_t reg,uint8_t high,uint8_t low) { return esp_rom_regi2c_read(block,host,reg)>>low&((1u<<(high-low+1))-1); }
void esp_rom_regi2c_write(uint8_t block,uint8_t host,uint8_t reg,uint8_t value) { (void)host;analog_writes++;analog[block][reg]=value;if(block==0x69 && reg==6) { temp_started=now;SENS.sar_tctrl.tsens_ready=0; }if(block==0x61 && reg==0 && (value&1)) { ocode_runs++;ocode_clock_unsafe=SYSTEM.sysclk_conf.soc_clk_sel!=0 || !!(REG_READ(RTC_CNTL_ANA_CONF_REG)&RTC_CNTL_GLITCH_RST_EN);uint32_t mask=RTC_CNTL_BB_I2C_FORCE_PD|RTC_CNTL_BBPLL_FORCE_PD|RTC_CNTL_BBPLL_I2C_FORCE_PD;ocode_pll_active=!!((REG_READ(RTC_CNTL_OPTIONS0_REG)&mask)!=mask);analog[0x61][3]=ocode_ready?9:0; }if(clock_locked) *(uint32_t *)I2C_MST_ANA_CONF0_REG|=I2C_MST_BBPLL_CAL_DONE; }
void esp_rom_regi2c_write_mask(uint8_t block,uint8_t host,uint8_t reg,uint8_t high,uint8_t low,uint8_t value) { unsigned mask=((1u<<(high-low+1))-1)<<low;esp_rom_regi2c_write(block,host,reg,(analog[block][reg]&~mask)|((value<<low)&mask)); }
void rom_i2c_writeReg_Mask(unsigned block,unsigned host,unsigned reg,unsigned high,unsigned low,unsigned value) { esp_rom_regi2c_write_mask(block,host,reg,high,low,value); }
uint32_t ets_efuse_get_read_register_address(unsigned block) { return block==0?0x60007030:block==1?0x60007044:0x6000705c+(block-2)*32; }

unsigned ets_efuse_get_key_purpose(unsigned block) { return block>=4 && block<=9?(*(uint32_t *)(uintptr_t)(0x6000702c+((88+(block-4)*4)/32)*4)>>((88+(block-4)*4)%32))&15:0; }
bool ets_efuse_secure_boot_enabled(void) { return (*(uint32_t *)0x60007038>>20)&1; }
bool ets_efuse_cache_encryption_enabled(void) { return (*(uint32_t *)0x60007034>>18)&1; }
void model_register_temperature(unsigned raw) { temp_raw=raw;SENS.sar_tctrl.tsens_ready=0; }
void model_register_touch(unsigned value,unsigned status) { SENS.sar_touch_status[3].touch_pad_data=value;RTCCNTL.int_raw.val=status; }
unsigned model_register_touch_clock(void) { return RTCCNTL.touch_ctrl2.touch_clkgate_en; }
unsigned model_register_temperature_clock(void) { return SENS.sar_peri_clk_gate_conf.tsens_clk_en; }

unsigned model_register_entropy_running(void) { return entropy_running; }

unsigned model_register_analog_writes(void) { return analog_writes; }

uint64_t model_register_time(void) { return now; }

void model_register_ocode(unsigned ready) { ocode_ready=ready; }
unsigned model_register_ocode_runs(void) { return ocode_runs; }
unsigned model_register_ocode_pll_active(void) { return ocode_pll_active; }
void model_register_temperature_ready(unsigned ready) { temp_available=ready;SENS.sar_tctrl.tsens_ready=0; }
uint64_t model_register_temperature_settle(void) { return temp_settle; }
unsigned model_register_ocode_clock_unsafe(void) { return ocode_clock_unsafe; }
