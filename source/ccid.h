/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
unsigned ccid_next_ms(void);
#include <stdint.h>
#define CCID_MAX_MSG 8192u
void smartcard_reset(void);
unsigned smartcard_request(const uint8_t *in,unsigned n,uint8_t *out);
void ccid_reset(void);
void ccid_receive(const uint8_t *packet,unsigned size);
void ccid_poll(void);
void ccid_keepalive(void);
void ccid_abort(unsigned slot,unsigned sequence);
int ccid_send(const uint8_t *packet,unsigned size);
int transport_external_begin(int switch_channel);
void transport_external_end(void);
void transport_external_cancel(void);
void led_wink(void);
