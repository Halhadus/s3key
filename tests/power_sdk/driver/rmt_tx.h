/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stddef.h>
#include <stdint.h>
#define ESP_OK 0
#define RMT_CLK_SRC_DEFAULT 0
typedef void *rmt_channel_handle_t;
typedef void *rmt_encoder_handle_t;
typedef struct { unsigned level0,duration0,level1,duration1; } rmt_symbol_word_t;
typedef struct { int gpio_num,clk_src;unsigned resolution_hz,mem_block_symbols,trans_queue_depth; } rmt_tx_channel_config_t;
typedef struct { unsigned unused; } rmt_copy_encoder_config_t;
typedef struct { unsigned loop_count; } rmt_transmit_config_t;
int rmt_new_tx_channel(const rmt_tx_channel_config_t *,rmt_channel_handle_t *);
int rmt_new_copy_encoder(const rmt_copy_encoder_config_t *,rmt_encoder_handle_t *);
int rmt_enable(rmt_channel_handle_t);
int rmt_disable(rmt_channel_handle_t);
int rmt_transmit(rmt_channel_handle_t,rmt_encoder_handle_t,const void *,size_t,const rmt_transmit_config_t *);
int rmt_tx_wait_all_done(rmt_channel_handle_t,int);
