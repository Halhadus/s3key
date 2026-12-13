/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "runtime.h"
#include "mmio.h"
#include "soc/system_struct.h"
#include "soc/rmt_struct.h"
static unsigned led_pin,led_ready;
int s3_led_init(unsigned pin) { if(pin>48) return 0;led_pin=pin;s3_gpio_output(pin,0);s3_write(S3_GPIO+0x554+4*pin,81);SYSTEM.perip_clk_en0.rmt_clk_en=1;SYSTEM.perip_rst_en0.rmt_rst=1;SYSTEM.perip_rst_en0.rmt_rst=0;RMT.sys_conf.clk_en=0;led_ready=1;return 1; }
int s3_led_write(uint32_t color,int grb) {
    if(!led_ready) return 0;SYSTEM.perip_clk_en0.rmt_clk_en=1;RMT.sys_conf.clk_en=1;RMT.sys_conf.mem_clk_force_on=1;RMT.sys_conf.mem_force_pu=1;RMT.sys_conf.mem_force_pd=0;RMT.sys_conf.apb_fifo_mask=1;RMT.sys_conf.sclk_div_num=7;RMT.sys_conf.sclk_div_a=0;RMT.sys_conf.sclk_div_b=0;RMT.sys_conf.sclk_sel=1;RMT.sys_conf.sclk_active=1;RMT.chnconf0[0].val=0;RMT.chnconf0[0].div_cnt_chn=1;RMT.chnconf0[0].mem_size_chn=1;RMT.chnconf0[0].idle_out_en_chn=1;RMT.chnconf0[0].idle_out_lv_chn=0;RMT.chnconf0[0].mem_rd_rst_chn=1;RMT.chnconf0[0].mem_rd_rst_chn=0;RMT.chnconf0[0].apb_mem_rst_chn=1;RMT.chnconf0[0].apb_mem_rst_chn=0;
    uint8_t bytes[3]={color>>16,color>>8,color};if(grb) { uint8_t r=bytes[0];bytes[0]=bytes[1];bytes[1]=r; }for(unsigned i=0;i<24;i++) { unsigned one=bytes[i/8]>>(7-i%8)&1;s3_write(0x60016800+4*i,(1u<<15)|(one?9u:3u)|((one?3u:9u)<<16)); }s3_write(0x60016860,3500|(3500u<<16));s3_write(0x60016864,0);RMT.int_clr.val=~0u;RMT.chnconf0[0].conf_update_chn=1;RMT.chnconf0[0].tx_start_chn=1;uint64_t end=s3_time_us()+20000;while(!(RMT.int_raw.val&1) && s3_time_us()<end) {}int ok=!!(RMT.int_raw.val&1);RMT.chnconf0[0].tx_stop_chn=1;RMT.sys_conf.sclk_active=0;RMT.sys_conf.mem_clk_force_on=0;RMT.sys_conf.mem_force_pu=0;RMT.sys_conf.clk_en=0;SYSTEM.perip_clk_en0.rmt_clk_en=0;s3_gpio_write(led_pin,0);return ok;
}
