/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "runtime.h"
#include "rom_api.h"
#include "mmio.h"
#include "soc/sens_struct.h"
int s3_temperature(int32_t *out) {
    if(!out) return 0;
    static const int offsets[5]={-1,-2,0,1,2};static const unsigned dac[5]={7,5,15,11,10};static const int minimum[5]={20,50,-10,-30,-40},maximum[5]={100,125,80,50,20};
    uint32_t old=s3_irq_save();SENS.sar_peri_clk_gate_conf.tsens_clk_en=1;SENS.sar_peri_reset_conf.tsens_reset=1;SENS.sar_peri_reset_conf.tsens_reset=0;s3_change(0x6000e044,1u<<18,0);s3_change(0x6000e048,1u<<16,1u<<16);s3_irq_restore(old);int ok=0;
    for(unsigned i=0;i<5 && !ok;i++) { old=s3_irq_save();rom_i2c_writeReg_Mask(0x69,1,6,3,0,dac[i]);SENS.sar_tctrl.tsens_clk_div=6;SENS.sar_tctrl.tsens_power_up_force=1;SENS.sar_tctrl2.tsens_xpd_force=1;SENS.sar_tctrl.tsens_power_up=1;s3_irq_restore(old);s3_delay_us(100);SENS.sar_tctrl.tsens_dump_out=1;uint64_t end=s3_time_us()+1000;while(!SENS.sar_tctrl.tsens_ready && s3_time_us()<end) {}int ready=SENS.sar_tctrl.tsens_ready;uint32_t raw=SENS.sar_tctrl.tsens_out;SENS.sar_tctrl.tsens_dump_out=0;SENS.sar_tctrl.tsens_power_up=0;SENS.sar_tctrl.tsens_power_up_force=0;SENS.sar_tctrl2.tsens_xpd_force=0;if(!ready) break;
        int32_t temperature=((int32_t)raw*4386-278800*offsets[i]-205200)/10;if(s3_efuse_field(2,128,2)==1) { unsigned calibration=s3_efuse_field(2,132,9);temperature-=(calibration&256?-(int)(calibration&255):(int)calibration)*100; }if(temperature>=minimum[i]*1000 && temperature<=maximum[i]*1000) { *out=temperature;ok=1; }
    }old=s3_irq_save();SENS.sar_peri_clk_gate_conf.tsens_clk_en=0;s3_change(0x6000e048,1u<<16,0);s3_irq_restore(old);return ok;
}
