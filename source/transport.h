/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
void hid_receive(const uint8_t packet[64]);
void hid_poll(void);
void hid_reset(void);
int hid_send(const uint8_t packet[64]);
void transport_service(void);
void transport_progress(void);
void transport_wait(unsigned timeout_ms);
unsigned transport_next_ms(void);
int transport_mounted(void);
void platform_reboot(void);
