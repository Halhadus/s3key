/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "runtime.h"
#include <stdlib.h>
#include <stdint.h>
static uint8_t memory[32768] __attribute__((aligned(16)));
uint32_t s3_irq_save(void) { return 0; }
void s3_irq_restore(uint32_t state) { (void)state; }
void s3_panic(void) { abort(); }
void model_heap_reset(void) { s3_heap_init(memory,sizeof(memory)); }
