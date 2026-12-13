/* Modified for S3Key: local ESP32-S3 implementation. */
/*
 * SPDX-FileCopyrightText: Copyright (c) 2019 Ha Thach (tinyusb.org)
 * SPDX-License-Identifier: MIT
 *
 */

#ifndef TUSB_DCD_H_
#define TUSB_DCD_H_

#include "usb_common.h"
#include "usb_queue.h"

//--------------------------------------------------------------------+
// MACRO CONSTANT TYPEDEF PROTYPES
//--------------------------------------------------------------------+

// Bus reset is reported as two edges. BUS_RESET_START is optional: a controller that
// cannot tell the edges apart emits only BUS_RESET_END, which stays self-sufficient (it
// performs the full teardown with or without a preceding START). Emit START when reset
// signaling is detected - the link is unusable and the speed is not negotiated yet - so
// the stack stops using endpoints immediately instead of at the end of the reset.
typedef enum {
  DCD_EVENT_INVALID = 0,     // 0
  DCD_EVENT_BUS_RESET_START, // 1
  DCD_EVENT_BUS_RESET_END,   // 2 with negotiated speed
  DCD_EVENT_UNPLUGGED,       // 3
  DCD_EVENT_SOF,             // 4
  DCD_EVENT_SUSPEND,         // 5
  DCD_EVENT_RESUME,          // 6
  DCD_EVENT_SETUP_RECEIVED,  // 7
  DCD_EVENT_XFER_COMPLETE,   // 8
  USBD_EVENT_FUNC_CALL,      // 9 Not an DCD event, just a convenient way to defer ISR function
  DCD_EVENT_COUNT
} dcd_eventid_t;

typedef struct TU_ATTR_ALIGNED(4) {
  uint8_t rhport;
  uint8_t event_id;
  uint8_t setup_tagid; // SETUP_RECEIVED: the DCD's tag, handed back by dcd_edpt0_setup_begin()
  uint8_t setup_seq;   // SETUP_RECEIVED: stamped by usbd when queued, the DCD leaves it alone

  union {
    // BUS RESET
    struct {
      tusb_speed_t speed;
    } bus_reset;

    // SOF
    struct {
      uint32_t frame_count;
    }sof;

    // SETUP_RECEIVED
    tusb_control_request_t setup_received;

    // XFER_COMPLETE
    struct {
      uint8_t  ep_addr;
      uint8_t  result;
      uint32_t len;
    }xfer_complete;

    // FUNC_CALL
    struct {
      void (*func) (void* param);
      void* param;
    }func_call;
  };
} dcd_event_t;

//--------------------------------------------------------------------+
// Controller API
//--------------------------------------------------------------------+

// optional dcd configuration, called by tud_configure()
bool dcd_configure(uint8_t rhport, uint32_t cfg_id, const void* cfg_param);

// Initialize controller to device mode
bool dcd_init(uint8_t rhport, const tusb_rhport_init_t* rh_init);

// Deinitialize controller, unset device mode.
bool dcd_deinit(uint8_t rhport);

// Interrupt Handler, also declared by usbd.h: whichever header comes first declares it
#ifndef TUSB_USBD_H_
void dcd_int_handler(uint8_t rhport);
#endif

// Enable device interrupt
void dcd_int_enable (uint8_t rhport);

// Disable device interrupt
void dcd_int_disable(uint8_t rhport);

// Receive Set Address request, mcu port must also include status IN response
void dcd_set_address(uint8_t rhport, uint8_t dev_addr);

// Wake up host
void dcd_remote_wakeup(uint8_t rhport);

// Connect by enabling internal pull-up resistor on D+/D-
void dcd_connect(uint8_t rhport);

// Disconnect by disabling internal pull-up resistor on D+/D-
void dcd_disconnect(uint8_t rhport);

// Enable/Disable Start-of-frame interrupt. Default is disabled
void dcd_sof_enable(uint8_t rhport, bool en);

//--------------------------------------------------------------------+
// Endpoint API
//--------------------------------------------------------------------+

// Invoked when the stack starts processing a SETUP, with the setup_tagid its DCD put in the event.
// A DCD can then drop EP0 arms and stalls made for a SETUP that a newer one superseded. Return false
// if it is already superseded (newer SETUP or bus reset): the stack drops it unprocessed. True does
// not prevent a later supersession. This API is optional.
bool dcd_edpt0_setup_begin(uint8_t rhport, uint8_t setup_tagid);

// Invoked when a control transfer's status stage is complete.
// May help DCD to prepare for next control transfer, this API is optional.
void dcd_edpt0_status_complete(uint8_t rhport, tusb_control_request_t const * request);

// Configure endpoint's registers according to descriptor
bool dcd_edpt_open            (uint8_t rhport, tusb_desc_endpoint_t const * desc_ep);

// Close all non-control endpoints, cancel all pending transfers if any.
// Invoked when switching from a non-zero Configuration by SET_CONFIGURE therefore
// required for multiple configuration support.
void dcd_edpt_close_all       (uint8_t rhport);

// Submit a transfer, When complete dcd_event_xfer_complete() is invoked to notify the stack
bool dcd_edpt_xfer            (uint8_t rhport, uint8_t ep_addr, uint8_t * buffer, uint16_t total_bytes, bool is_isr);

// Stall endpoint, any queuing transfer should be removed from endpoint
void dcd_edpt_stall           (uint8_t rhport, uint8_t ep_addr);

// clear stall, data toggle is also reset to DATA0
// This API never calls with control endpoints, since it is auto cleared when receiving setup packet
void dcd_edpt_clear_stall     (uint8_t rhport, uint8_t ep_addr);

// Abort the transfer of an endpoint that isn't stalled, if any, without stalling it: the endpoint is left idle with its
// data toggle kept, and the aborted transfer reports no completion (one already reported is not taken back).
// Return false if not supported: usbd_edpt_abort() then stalls and clears the endpoint instead.
// This API is optional, and never called with control endpoints.
bool dcd_edpt_abort_xfer      (uint8_t rhport, uint8_t ep_addr);

//--------------------------------------------------------------------+
// Event API (implemented by stack)
//--------------------------------------------------------------------+

// Called by DCD to notify device stack
extern void dcd_event_handler(dcd_event_t const * event, bool in_isr);

// helper to send bus signal event
TU_ATTR_ALWAYS_INLINE static inline void dcd_event_bus_signal (uint8_t rhport, dcd_eventid_t eid, bool in_isr) {
  dcd_event_t event;
  event.rhport = rhport;
  event.event_id = eid;
  // DCDs without a frame counter signal DCD_EVENT_SOF here, and usbd reads sof.frame_count (GCC 14 LTO:
  // -Wmaybe-uninitialized). eid is a constant at almost every call site, so only SOF sites pay the store.
  if (eid == DCD_EVENT_SOF) {
    event.sof.frame_count = 0;
  }
  dcd_event_handler(&event, in_isr);
}

// helper to send bus reset event
TU_ATTR_ALWAYS_INLINE static inline  void dcd_event_bus_reset (uint8_t rhport, tusb_speed_t speed, bool in_isr) {
  dcd_event_t event;
  event.rhport = rhport;
  event.event_id = DCD_EVENT_BUS_RESET_END;
  event.bus_reset.speed = speed;
  dcd_event_handler(&event, in_isr);
}

// helper to send setup received, tagged with setup_tagid for dcd_edpt0_setup_begin()
TU_ATTR_ALWAYS_INLINE static inline void dcd_event_setup_received_tagid(uint8_t rhport, uint8_t const * setup, uint8_t setup_tagid, bool in_isr) {
  dcd_event_t event;
  event.rhport = rhport;
  event.event_id = DCD_EVENT_SETUP_RECEIVED;
  event.setup_tagid = setup_tagid;
  (void) memcpy(&event.setup_received, setup, sizeof(tusb_control_request_t));
  // USB wire format is little-endian. Convert multi-byte fields to host byte order
  // so the stack always sees correct values regardless of CPU endianness.
  event.setup_received.wValue  = tu_le16toh(event.setup_received.wValue);
  event.setup_received.wIndex  = tu_le16toh(event.setup_received.wIndex);
  event.setup_received.wLength = tu_le16toh(event.setup_received.wLength);
  dcd_event_handler(&event, in_isr);
}

// helper to send setup received
TU_ATTR_ALWAYS_INLINE static inline void dcd_event_setup_received(uint8_t rhport, uint8_t const * setup, bool in_isr) {
  dcd_event_setup_received_tagid(rhport, setup, 0, in_isr);
}

// helper to send transfer complete event
TU_ATTR_ALWAYS_INLINE static inline void dcd_event_xfer_complete (uint8_t rhport, uint8_t ep_addr, uint32_t xferred_bytes, uint8_t result, bool in_isr) {
  dcd_event_t event;
  event.rhport = rhport;
  event.event_id = DCD_EVENT_XFER_COMPLETE;
  event.xfer_complete.ep_addr = ep_addr;
  event.xfer_complete.len     = xferred_bytes;
  event.xfer_complete.result  = result;
  dcd_event_handler(&event, in_isr);
}

TU_ATTR_ALWAYS_INLINE static inline void dcd_event_sof(uint8_t rhport, uint32_t frame_count, bool in_isr) {
  dcd_event_t event;
  event.rhport = rhport;
  event.event_id = DCD_EVENT_SOF;
  event.sof.frame_count = frame_count;
  dcd_event_handler(&event, in_isr);
}

#endif
