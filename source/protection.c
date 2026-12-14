/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "runtime.h"
#include "rom_api.h"
#include "hal/memprot_ll.h"
#include "hal/mwdt_ll.h"
#include "hal/rwdt_ll.h"
#include "hal/brownout_ll.h"
#include "soc/timer_group_struct.h"
#include "soc/system_struct.h"
#include "soc/interrupts.h"
static unsigned watchdog_ready;
static void S3_IRAM violation(void *unused) { (void)unused;s3_panic(); }
void s3_watchdog_init(void) { brownout_ll_intr_enable(false);brownout_ll_ana_reset_enable(false);brownout_ll_set_intr_wait_cycles(2);brownout_ll_enable_flash_suspend(true);brownout_ll_enable_rf_power_down(true);brownout_ll_clear_count();brownout_ll_reset_config(true,0x3ff,BROWNOUT_RESET_LEVEL_SYSTEM);brownout_ll_set_threshold(7);brownout_ll_bod_enable(true); SYSTEM.perip_clk_en0.timergroup_clk_en=1;SYSTEM.perip_rst_en0.timergroup_rst=0;mwdt_ll_write_protect_disable(&TIMERG0);mwdt_ll_disable(&TIMERG0);mwdt_ll_enable_clock(&TIMERG0,true);mwdt_ll_set_prescaler(&TIMERG0,80);mwdt_ll_config_stage(&TIMERG0,WDT_STAGE0,10000000,WDT_STAGE_ACTION_RESET_SYSTEM);for(unsigned i=1;i<4;i++) mwdt_ll_disable_stage(&TIMERG0,i);mwdt_ll_set_cpu_reset_length(&TIMERG0,7);mwdt_ll_set_sys_reset_length(&TIMERG0,7);mwdt_ll_set_flashboot_en(&TIMERG0,false);mwdt_ll_feed(&TIMERG0);mwdt_ll_enable(&TIMERG0);mwdt_ll_write_protect_enable(&TIMERG0);watchdog_ready=1;rwdt_ll_write_protect_disable(&RTCCNTL);rwdt_ll_disable(&RTCCNTL);rwdt_ll_set_flashboot_en(&RTCCNTL,false);rwdt_ll_config_stage(&RTCCNTL,WDT_STAGE0,3000000u>>s3_efuse_field(0,80,2),WDT_STAGE_ACTION_RESET_RTC);for(unsigned i=1;i<4;i++) rwdt_ll_disable_stage(&RTCCNTL,i);rwdt_ll_set_cpu_reset_length(&RTCCNTL,7);rwdt_ll_set_sys_reset_length(&RTCCNTL,7);rwdt_ll_feed(&RTCCNTL);rwdt_ll_enable(&RTCCNTL);rwdt_ll_write_protect_enable(&RTCCNTL); }
void S3_IRAM s3_watchdog_feed(void) { if(!watchdog_ready) return;mwdt_ll_write_protect_disable(&TIMERG0);mwdt_ll_feed(&TIMERG0);mwdt_ll_write_protect_enable(&TIMERG0);rwdt_ll_write_protect_disable(&RTCCNTL);rwdt_ll_feed(&RTCCNTL);rwdt_ll_write_protect_enable(&RTCCNTL); }
static int permissions(void) {
    void (*iram[4])(bool *,bool *,bool *)={memprot_ll_iram0_get_pms_area_0,memprot_ll_iram0_get_pms_area_1,memprot_ll_iram0_get_pms_area_2,memprot_ll_iram0_get_pms_area_3};void (*dram[4])(bool *,bool *)={memprot_ll_dram0_get_pms_area_0,memprot_ll_dram0_get_pms_area_1,memprot_ll_dram0_get_pms_area_2,memprot_ll_dram0_get_pms_area_3};bool r,w,x;
    for(unsigned i=0;i<4;i++) { iram[i](&r,&w,&x);if(r!=(i<3) || w || x!=(i<3)) return 0;dram[i](&r,&w);if(r!=(i!=2) || w!=(i==1 || i==3)) return 0; }
    memprot_ll_icache_get_pms_area_0(&r,&w,&x);if(r || w || x) return 0;memprot_ll_icache_get_pms_area_1(&r,&w,&x);if(r || w || x) return 0;
    for(unsigned i=0;i<2;i++) if(memprot_ll_rtcfast_get_pms_area(0,&r,&w,&x,MEMP_HAL_WORLD_0,i?MEMP_HAL_AREA_HIGH:MEMP_HAL_AREA_LOW)!=0 || !r || !w || x) return 0;return 1;
}
int s3_memory_protect(const void *stack_guard,const void *stack_bottom) {
    if((uintptr_t)stack_guard%256 || (uintptr_t)stack_bottom-(uintptr_t)stack_guard!=256) return 0;
    extern uint8_t __iram_end[];uintptr_t split=((uintptr_t)__iram_end+255)&~(uintptr_t)255;void *instruction=(void *)split;uint32_t state=s3_irq_save();
    if(memprot_ll_get_iram0_dram0_split_line_lock() || memprot_ll_iram0_get_pms_lock() || memprot_ll_dram0_get_pms_lock()) { s3_irq_restore(state);return 0; }
    int ok=s3_control_protect() && memprot_ll_iram0_set_monitor_en(0,false)==0 && memprot_ll_dram0_set_monitor_en(0,false)==0 && memprot_ll_set_iram0_split_line_I_0(instruction)==0 && memprot_ll_set_iram0_split_line_I_1(instruction)==0 && memprot_ll_set_iram0_split_line_main_I_D(instruction)==0 && memprot_ll_set_dram0_split_line_D_0(stack_guard)==0 && memprot_ll_set_dram0_split_line_D_1(stack_bottom)==0;
    memprot_ll_icache_set_pms_area_0(false,false,false);memprot_ll_icache_set_pms_area_1(false,false,false);memprot_ll_iram0_set_pms_area_0(true,false,true);memprot_ll_iram0_set_pms_area_1(true,false,true);memprot_ll_iram0_set_pms_area_2(true,false,true);memprot_ll_iram0_set_pms_area_3(false,false,false);memprot_ll_dram0_set_pms_area_0(true,false);memprot_ll_dram0_set_pms_area_1(true,true);memprot_ll_dram0_set_pms_area_2(false,false);memprot_ll_dram0_set_pms_area_3(true,true);
    ok=ok && s3_irq_attach(ETS_CORE0_IRAM0_PMS_INTR_SOURCE,3,violation,0);if(ok) intr_matrix_set(0,ETS_CORE0_DRAM0_PMS_INTR_SOURCE,3);ok=ok && memprot_ll_iram0_set_monitor_intrclr(0)==0 && memprot_ll_iram0_reset_monitor_intrclr(0)==0 && memprot_ll_dram0_set_monitor_intrclr(0)==0 && memprot_ll_dram0_reset_monitor_intrclr(0)==0 && memprot_ll_iram0_set_monitor_en(0,true)==0 && memprot_ll_dram0_set_monitor_en(0,true)==0;
    uint32_t rtc_source=0;bool rtc_locked=false;ok=ok && memprot_ll_get_pif_constraint_lock(0,&rtc_locked)==0 && !rtc_locked && memprot_ll_rtcfast_set_monitor_en(0,false)==0 && memprot_ll_set_rtcfast_split_line(0,(void *)0x600fe000,MEMP_HAL_WORLD_0)==0 && memprot_ll_rtcfast_set_pms_area(0,true,true,false,MEMP_HAL_WORLD_0,MEMP_HAL_AREA_LOW)==0 && memprot_ll_rtcfast_set_pms_area(0,true,true,false,MEMP_HAL_WORLD_0,MEMP_HAL_AREA_HIGH)==0 && memprot_ll_rtcfast_get_intr_source_num(0,&rtc_source)==0;
    if(ok) { intr_matrix_set(0,rtc_source,3);ok=memprot_ll_rtcfast_set_monitor_intrclr(0)==0 && memprot_ll_rtcfast_reset_monitor_intrclr(0)==0 && memprot_ll_rtcfast_set_monitor_en(0,true)==0 && memprot_ll_set_pif_constraint_lock(0)==0 && memprot_ll_rtcfast_set_monitor_lock(0)==0 && memprot_ll_get_pif_constraint_lock(0,&rtc_locked)==0 && rtc_locked; }
    if(ok) { memprot_ll_set_iram0_dram0_split_line_lock();memprot_ll_iram0_set_pms_lock();memprot_ll_dram0_set_pms_lock();ok=memprot_ll_iram0_set_monitor_lock(0)==0 && memprot_ll_dram0_set_monitor_lock(0)==0 && memprot_ll_get_iram0_split_line_main_I_D()==instruction && memprot_ll_get_dram0_split_line_D_0()==stack_guard && memprot_ll_get_dram0_split_line_D_1()==stack_bottom && memprot_ll_get_iram0_dram0_split_line_lock() && memprot_ll_iram0_get_pms_lock() && memprot_ll_dram0_get_pms_lock(); }
    ok=ok && permissions();s3_irq_restore(state);if(ok) s3_irq_enable(3,1);return ok;
}
