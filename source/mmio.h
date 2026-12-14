/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#ifdef S3KEY_REGISTER_MODEL
uint32_t s3_read(uintptr_t address);
void s3_write(uintptr_t address,uint32_t value);
#else
static inline __attribute__((always_inline)) uint32_t s3_read(uintptr_t address) { uint32_t v=*(volatile uint32_t *)address;__asm__ volatile("memw" ::: "memory");return v; }
static inline __attribute__((always_inline)) void s3_write(uintptr_t address,uint32_t value) { __asm__ volatile("memw" ::: "memory");*(volatile uint32_t *)address=value;__asm__ volatile("memw" ::: "memory"); }
#endif
static inline __attribute__((always_inline)) void s3_change(uintptr_t address,uint32_t mask,uint32_t value) { s3_write(address,(s3_read(address)&~mask)|(value&mask)); }
#define S3_GPIO 0x60004000u
#define S3_IOMUX 0x60009000u
#define S3_SYSTIMER 0x60023000u
#define S3_SYSTEM 0x600c0000u
#define S3_SYSCON 0x60026000u
#define S3_EXTMEM 0x600c4000u
#define S3_PSRAM 0x3c800000u
#define S3_PMS 0x600c1000u
