/* Modified for S3Key: local ESP32-S3 implementation. */
/*
 * SPDX-FileCopyrightText: Copyright (c) 2019 Ha Thach (tinyusb.org)
 * SPDX-License-Identifier: MIT
 *
 */

#pragma once
#include "usb_common.h"
typedef void (*usb_deferred_fn)(void *);

/* USB interrupt masking protects nested CPU0 critical sections. */
typedef struct {
  void (* interrupt_set)(bool enabled);
  uint32_t nested_count;
} usb_irq_lock_t;

#define USB_IRQ_LOCK_DEF(_name, _int_set) \
  usb_irq_lock_t _name = { .interrupt_set = _int_set, .nested_count = 0 }

TU_ATTR_ALWAYS_INLINE static inline void usb_irq_lock(usb_irq_lock_t *ctx, bool in_isr) {
  // Disable interrupts first to make nested_count increment atomic
  if (!in_isr && ctx->nested_count == 0) {
    ctx->interrupt_set(false);
  }
  ctx->nested_count++;
}

TU_ATTR_ALWAYS_INLINE static inline void usb_irq_unlock(usb_irq_lock_t *ctx, bool in_isr) {
  if (ctx->nested_count == 0) {
    return; // spin is not locked to begin with
  }

  ctx->nested_count--;

  // Only re-enable interrupts when fully unlocked
  if (!in_isr && ctx->nested_count == 0) {
    ctx->interrupt_set(true);
  }
}

typedef struct { bool locked; } usb_mutex_state_t;
typedef usb_mutex_state_t *usb_mutex_t;
static inline usb_mutex_t usb_mutex_create(usb_mutex_state_t *state) { state->locked=false;return state; }
static inline bool usb_mutex_delete(usb_mutex_t mutex) { mutex->locked=false;return true; }
static inline bool usb_mutex_lock(usb_mutex_t mutex) { if(mutex->locked) return false;mutex->locked=true;return true; }
static inline bool usb_mutex_unlock(usb_mutex_t mutex) { mutex->locked=false;return true; }

//--------------------------------------------------------------------+
// QUEUE API
//--------------------------------------------------------------------+
/* CPU0 consumes events; task-side reads/writes mask the USB interrupt.
 * Each item is copied before its index is published. Indices span twice the depth. */
typedef struct {
  void (* interrupt_set)(bool enabled);
  intptr_t* buffer;
  uint16_t item_len; // item size in intptr_t elements
  uint16_t depth;
  volatile uint16_t wr_idx;
  volatile uint16_t rd_idx;
} usb_event_queue_state_t;

typedef usb_event_queue_state_t* usb_event_queue_t;

// Alignment of _type without C11 _Alignof: the offset of a member that follows a char
#define USB_QUEUE_ALIGNOF(_type) offsetof(struct { char c_; _type t_; }, t_)

/* Depth and aligned whole-word items are checked at compile time. */
#define USB_QUEUE_DEF(_int_set, _name, _depth, _type)                                                 \
  TU_VERIFY_STATIC((_depth) > 0 && (_depth) <= 0x8000 &&                                               \
                   sizeof(_type) % sizeof(intptr_t) == 0 &&                                            \
                   USB_QUEUE_ALIGNOF(_type) % sizeof(intptr_t) == 0,                                 \
                   "queue depth must be 1..0x8000 and item whole, aligned intptr_t elements");         \
  intptr_t         _name##_buf[(_depth) * (sizeof(_type) / sizeof(intptr_t))];                         \
  usb_event_queue_state_t _name = {.interrupt_set = _int_set,                                                 \
                            .buffer        = _name##_buf,                                              \
                            .item_len      = sizeof(_type) / sizeof(intptr_t),                         \
                            .depth         = _depth}

TU_ATTR_ALWAYS_INLINE static inline uint16_t usb_queue_next(usb_event_queue_state_t const* q, uint16_t idx) {
  return (uint16_t) ((idx + 1u == 2u * q->depth) ? 0u : idx + 1u);
}

TU_ATTR_ALWAYS_INLINE static inline intptr_t* usb_queue_item(usb_event_queue_state_t const* q, uint16_t idx) {
  uint32_t const slot = (uint32_t) (idx >= q->depth ? idx - q->depth : idx);
  return q->buffer + slot * q->item_len;
}

// Copy one item between the queue storage and the caller's object
TU_ATTR_ALWAYS_INLINE static inline void usb_queue_copy(usb_event_queue_state_t const* q, void* dst, void const* src) {
  // USB units use -fno-strict-aliasing; volatile preserves publication order.
  volatile intptr_t* d = (volatile intptr_t*) dst;
  volatile intptr_t const* s = (volatile intptr_t const*) src;
  uint32_t const len = q->item_len;
  for (uint32_t i = 0; i < len; i++) {
    d[i] = s[i];
  }
}

TU_ATTR_ALWAYS_INLINE static inline usb_event_queue_t usb_queue_create(usb_event_queue_state_t* qdef) {
  qdef->wr_idx = 0;
  qdef->rd_idx = 0;
  return (usb_event_queue_t) qdef;
}

TU_ATTR_ALWAYS_INLINE static inline bool usb_queue_delete(usb_event_queue_t qhdl) {
  (void) qhdl;
  return true; // nothing to do
}

TU_ATTR_ALWAYS_INLINE static inline bool usb_queue_receive(usb_event_queue_t qhdl, void* data, uint32_t msec) {
  (void) msec; // not used, always behave as msec = 0

  qhdl->interrupt_set(false);

  // Only the task reads. Read wr_idx, then the item, then release the slot through rd_idx.
  uint16_t const rd = qhdl->rd_idx;
  bool const success = (qhdl->wr_idx != rd);
  if (success) {
    usb_queue_copy(qhdl, data, usb_queue_item(qhdl, rd));
    qhdl->rd_idx = usb_queue_next(qhdl, rd);
  }

  qhdl->interrupt_set(true);

  return success;
}

TU_ATTR_ALWAYS_INLINE static inline bool usb_queue_send(usb_event_queue_t qhdl, void const* data, bool in_isr) {
  if (!in_isr) {
    qhdl->interrupt_set(false);
  }

  uint16_t const wr = qhdl->wr_idx;
  uint16_t const rd = qhdl->rd_idx;
  uint16_t const count = (uint16_t) (wr >= rd ? (unsigned) (wr - rd) : wr + 2u * qhdl->depth - rd);
  bool const success = (count < qhdl->depth);
  if (success) {
    usb_queue_copy(qhdl, usb_queue_item(qhdl, wr), data);
    qhdl->wr_idx = usb_queue_next(qhdl, wr);
  }

  if (!in_isr) {
    qhdl->interrupt_set(true);
  }

  return success;
}

TU_ATTR_ALWAYS_INLINE static inline bool usb_queue_empty(usb_event_queue_t qhdl) {
  // A stale empty result defers an event until the next poll.
  uint16_t const wr = qhdl->wr_idx;
  return wr == qhdl->rd_idx;
}
