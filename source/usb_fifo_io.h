/* SPDX-FileCopyrightText: Copyright (c) 2019 Ha Thach (tinyusb.org)
 * SPDX-FileCopyrightText: Copyright (c) 2020 Reinhard Panhuber
 * SPDX-License-Identifier: MIT
 * Modified for S3Key: fixed-address 32-bit USB FIFO access.
 */
#pragma once
#include <stdint.h>
#include <stddef.h>
void usb_fifo_write(volatile uint32_t *fifo,const uint8_t *data,size_t size);
void usb_fifo_read(const volatile uint32_t *fifo,uint8_t *data,size_t size);
