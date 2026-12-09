/* SPDX-License-Identifier: GPL-3.0-or-later. WS2812 status output. */
#include "key.h"
#include "board.h"
#include "power.h"
#include "sdkconfig.h"
#include "driver/rmt_tx.h"
static rmt_channel_handle_t channel;
static rmt_encoder_handle_t encoder;
static rmt_symbol_word_t symbols[25];
static unsigned awaiting,wink_at,winking,suspended=1,last_color=~0u,last_at;
int board_led_init(void) {
#if CONFIG_S3KEY_RGB_GPIO >= 0
    rmt_tx_channel_config_t c={.gpio_num=CONFIG_S3KEY_RGB_GPIO,.clk_src=RMT_CLK_SRC_DEFAULT,.resolution_hz=10000000,.mem_block_symbols=64,.trans_queue_depth=1};rmt_copy_encoder_config_t e={};return rmt_new_tx_channel(&c,&channel)==ESP_OK && rmt_new_copy_encoder(&e,&encoder)==ESP_OK;
#else
    return 1;
#endif
}
void board_led_presence(int waiting) { awaiting=!!waiting;last_at=ticks()-50; }
void board_led_wink(void) { wink_at=ticks();winking=1; }
void board_led_suspend(int value) { if(suspended!=(unsigned)!!value) { suspended=!!value;last_at=ticks()-50;last_color=~0u; } }
static unsigned status_color(void) { unsigned blink=(ticks()/250)&1;return suspended?0:recovery_mode || crypto_fault?0x080000:awaiting?(blink?0x080400:0):winking?(blink?0x060006:0):0x000100; }
unsigned board_led_next_ms(void) { return channel && (awaiting || winking || status_color()!=last_color)?deadline_ms(ticks(),last_at,50):UINT32_MAX; }
void board_led_poll(void) { if(!channel || (uint32_t)(ticks()-last_at)<50) return;last_at=ticks();if(winking && (uint32_t)(ticks()-wink_at)>=3000) winking=0;unsigned color=status_color();if(color==last_color) return;uint8_t rgb[3]={color>>16,color>>8,color};
#if CONFIG_S3KEY_RGB_GRB
    uint8_t r=rgb[0];rgb[0]=rgb[1];rgb[1]=r;
#endif
    for(unsigned i=0;i<24;i++) { unsigned one=(rgb[i/8]>>(7-i%8))&1;symbols[i]=(rmt_symbol_word_t){.level0=1,.duration0=one?9:3,.level1=0,.duration1=one?3:9}; }symbols[24]=(rmt_symbol_word_t){.level0=0,.duration0=3500,.level1=0,.duration1=3500};rmt_transmit_config_t tx={.loop_count=0};if(rmt_enable(channel)!=ESP_OK) return;int ok=rmt_transmit(channel,encoder,symbols,sizeof(symbols),&tx)==ESP_OK && rmt_tx_wait_all_done(channel,20)==ESP_OK;if(rmt_disable(channel)==ESP_OK && ok) last_color=color; }
