/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
unsigned vault_request(uint32_t channel,const uint8_t *input,unsigned size,uint8_t *output);
void vault_reset(void);
void vault_channel_reset(uint32_t channel);
void vault_poll(void);
unsigned vault_next_ms(void);
