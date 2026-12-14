/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#define S3_IRAM __attribute__((section(".iram.text"),noinline))
typedef void (*S3Interrupt)(void *);
uint32_t s3_irq_save(void);
void s3_irq_restore(uint32_t state);
int s3_irq_attach(unsigned source,unsigned number,S3Interrupt handler,void *argument);
void s3_irq_enable(unsigned number,int enabled);
void s3_runtime_init(void);
void s3_cache_init(void);
int s3_clock_init(void);
void s3_wait(uint32_t milliseconds);
uint64_t s3_time_us(void);
void s3_delay_us(uint32_t microseconds);
unsigned s3_cpu_mhz(void);
int s3_cpu_set_mhz(unsigned mhz);
void s3_reset(void) __attribute__((noreturn));
void s3_panic(void) __attribute__((noreturn));
void s3_accelerator_progress(void);
int s3_accelerator_wait(uintptr_t address,uint32_t mask,uint32_t expected,uint32_t timeout_us);
int s3_control_protect(void);
void s3_watchdog_init(void);
void s3_watchdog_feed(void);
void s3_window_spill(void);
int s3_memory_protect(const void *stack_guard,const void *stack_bottom);
int s3_external_memory_protect(void);
void s3_heap_init(void *memory,size_t size);
void *s3_alloc(size_t size);
void s3_free(void *pointer);
void *s3_calloc(size_t count,size_t size);
void *s3_realloc(void *pointer,size_t size);
size_t s3_heap_available(void);
void s3_gpio_input(unsigned pin,int pullup);
void s3_gpio_output(unsigned pin,int value);
void s3_gpio_write(unsigned pin,int value);
int s3_gpio_read(unsigned pin);
int s3_flash_read(uint32_t address,void *out,size_t size,int decrypt);
int s3_flash_write(uint32_t address,const void *input,size_t size,int encrypt);
int s3_flash_erase(uint32_t address,size_t size);
uint32_t s3_efuse_field(unsigned block,unsigned bit,unsigned width);
int s3_security_check(void);
unsigned s3_psram_init(void);
int s3_entropy(void *output,size_t size);
int s3_temperature(int32_t *millidegrees);
int s3_touch_init(unsigned pin);
int s3_touch_sample(uint32_t *value);
void s3_touch_stop(void);
int s3_led_init(unsigned pin);
int s3_led_write(uint32_t color,int grb);
int s3_usb_phy_init(void);
void s3_crypto_cleanup(void);
