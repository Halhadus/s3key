/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "runtime.h"
#include "mmio.h"
static void digital(unsigned pin) { if(pin<22) s3_change(0x60008484+4*pin,(1u<<19)|(1u<<16)|(1u<<27)|(1u<<28),0); }
static void check(unsigned pin) { if(pin>48 || pin==22 || pin==23 || pin==24 || pin==25) s3_panic(); }
void s3_gpio_input(unsigned pin,int pullup) { check(pin);digital(pin);s3_write(S3_GPIO+(pin<32?0x28:0x34),1u<<(pin&31));s3_change(S3_IOMUX+4+4*pin,(1u<<15)|(7u<<12)|(1u<<9)|(3u<<7),(1u<<15)|(1u<<12)|(1u<<9)|(pullup?1u<<8:0));s3_change(S3_GPIO+0x74+4*pin,1u<<2,0); }
void s3_gpio_write(unsigned pin,int value) { check(pin);s3_write(S3_GPIO+(pin<32?(value?8:12):(value?0x14:0x18)),1u<<(pin&31)); }
void s3_gpio_output(unsigned pin,int value) { check(pin);digital(pin);s3_gpio_write(pin,value);s3_change(S3_IOMUX+4+4*pin,(1u<<15)|(7u<<12)|(1u<<9)|(3u<<7),1u<<12);s3_write(S3_GPIO+0x554+4*pin,256);s3_change(S3_GPIO+0x74+4*pin,1u<<2,0);s3_write(S3_GPIO+(pin<32?0x24:0x30),1u<<(pin&31)); }
int s3_gpio_read(unsigned pin) { check(pin);return (s3_read(S3_GPIO+(pin<32?0x3c:0x40))>>(pin&31))&1; }
