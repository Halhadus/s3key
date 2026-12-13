/* SPDX-FileCopyrightText: Copyright (c) 2019 Ha Thach (tinyusb.org)
 * SPDX-FileCopyrightText: Copyright (c) 2020 Reinhard Panhuber
 * SPDX-License-Identifier: MIT
 * Modified for S3Key: fixed-address 32-bit USB FIFO access.
 */
#include "usb_fifo_io.h"
#include <string.h>
void usb_fifo_write(volatile uint32_t *fifo,const uint8_t *data,size_t size) {
    while(size>=4) { uint32_t word;memcpy(&word,data,4);*fifo=word;data+=4;size-=4; }
    if(size) { uint32_t word=0;memcpy(&word,data,size);*fifo=word; }
}
void usb_fifo_read(const volatile uint32_t *fifo,uint8_t *data,size_t size) {
    while(size>=4) { uint32_t word=*fifo;memcpy(data,&word,4);data+=4;size-=4; }
    if(size) { uint32_t word=*fifo;memcpy(data,&word,size); }
}
