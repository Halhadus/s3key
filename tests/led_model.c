/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../firmware/board.c"
static uint32_t now;
static unsigned enabled,enables,disables,transmits,failure,sent_color;
int recovery_mode,crypto_fault;
void model_led_reset(void) { channel=encoder=0;now=100;awaiting=wink_at=winking=last_at=enabled=enables=disables=transmits=failure=sent_color=0;suspended=1;last_color=~0u;recovery_mode=crypto_fault=0; }
void model_led_advance(unsigned ms) { now+=ms; }
void model_led_failure(unsigned value) { failure=value; }
unsigned model_led_count(unsigned i) { unsigned values[]={enabled,enables,disables,transmits,sent_color};return i<5?values[i]:0; }
uint32_t ticks(void) { return now; }
int rmt_new_tx_channel(const rmt_tx_channel_config_t *config,rmt_channel_handle_t *out) { if(config->resolution_hz!=10000000) return -1;*out=(void *)1;return ESP_OK; }
int rmt_new_copy_encoder(const rmt_copy_encoder_config_t *config,rmt_encoder_handle_t *out) { (void)config;*out=(void *)2;return ESP_OK; }
int rmt_enable(rmt_channel_handle_t handle) { (void)handle;if(enabled || failure==3) return -1;enabled=1;enables++;return ESP_OK; }
int rmt_disable(rmt_channel_handle_t handle) { (void)handle;if(!enabled) return -1;enabled=0;disables++;return ESP_OK; }
int rmt_transmit(rmt_channel_handle_t handle,rmt_encoder_handle_t enc,const void *input,size_t n,const rmt_transmit_config_t *config) { (void)handle;(void)enc;(void)config;if(!enabled || failure==1 || n!=25*sizeof(rmt_symbol_word_t)) return -1;const rmt_symbol_word_t *data=input;sent_color=0;for(unsigned i=0;i<24;i++) sent_color=(sent_color<<1)|(data[i].duration0==9);transmits++;return ESP_OK; }
int rmt_tx_wait_all_done(rmt_channel_handle_t handle,int timeout) { (void)handle;return enabled && timeout==20 && failure!=2?ESP_OK:-1; }
