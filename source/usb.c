/* Modified for S3Key: local ESP32-S3 implementation. */
/*
 * SPDX-FileCopyrightText: Copyright (c) 2019 Ha Thach (tinyusb.org)
 * SPDX-License-Identifier: MIT
 *
 */

#include "usb.h"
#include "runtime.h"
#include "usb_private.h"
#include "usb_device_private.h"
uint32_t tusb_time_millis_api(void) { return (uint32_t)(s3_time_us()/1000); }
bool tusb_init(void) { const tusb_rhport_init_t init={.role=TUSB_ROLE_DEVICE,.speed=TUSB_SPEED_FULL};return tud_rhport_init(0,&init); }
bool tusb_inited(void) { return tud_inited(); }
void tusb_int_handler(uint8_t rhport,bool in_isr) { (void)in_isr;if(!rhport) dcd_int_handler(0); }
bool tusb_deinit(uint8_t rhport) { return !rhport && tud_deinit(0); }

bool tu_edpt_claim(volatile uint8_t* ep_state, usb_mutex_t mutex) {

  // pre-check to help reducing mutex lock
  TU_VERIFY((*ep_state & (TU_EDPT_STATE_BUSY | TU_EDPT_STATE_CLAIMED | TU_EDPT_STATE_RX_PENDING)) == 0);
  TU_VERIFY(usb_mutex_lock(mutex));

  // can only claim the endpoint if it is not busy, not claimed yet and its received data is consumed.
  bool const available = (*ep_state & (TU_EDPT_STATE_BUSY | TU_EDPT_STATE_CLAIMED | TU_EDPT_STATE_RX_PENDING)) == 0;
  if (available) {
    *ep_state |= TU_EDPT_STATE_CLAIMED;
  }

  (void) usb_mutex_unlock(mutex);
  return available;
}

bool tu_edpt_release(volatile uint8_t* ep_state, usb_mutex_t mutex) {
  TU_VERIFY(usb_mutex_lock(mutex));

  // can only release the endpoint if it is claimed and not busy
  bool const ret = (*ep_state & (TU_EDPT_STATE_CLAIMED | TU_EDPT_STATE_BUSY)) == TU_EDPT_STATE_CLAIMED;
  if (ret) {
    *ep_state &= (uint8_t) ~TU_EDPT_STATE_CLAIMED;
  }

  (void) usb_mutex_unlock(mutex);
  return ret;
}

bool tu_edpt_validate(const tusb_desc_endpoint_t *desc_ep, tusb_speed_t speed) {
  const uint16_t size = tu_edpt_packet_size(desc_ep);
  if(speed != TUSB_SPEED_FULL || size == 0 || size > 64) return false;
  if(desc_ep->bmAttributes.xfer == TUSB_XFER_BULK) return size == 8 || size == 16 || size == 32 || size == 64;
  return desc_ep->bmAttributes.xfer == TUSB_XFER_INTERRUPT;
}

bool tu_bind_driver_to_ep_itf(uint8_t driver_id, uint8_t ep2drv[][2], uint8_t itf2drv[], uint8_t itf_max,
                              uint8_t ep_max, const uint8_t *p_desc, uint16_t desc_len) {
  const uint8_t *desc_end = p_desc + desc_len;
  while (tu_desc_in_bounds(p_desc, desc_end)) {
    const uint8_t desc_type = tu_desc_type(p_desc);

    if (desc_type == TUSB_DESC_ENDPOINT) {
      TU_ASSERT(tu_desc_len(p_desc) >= sizeof(tusb_desc_endpoint_t));
      const uint8_t ep_addr  = ((const tusb_desc_endpoint_t *)p_desc)->bEndpointAddress;
      const uint8_t ep_num   = tu_edpt_number(ep_addr);
      const uint8_t ep_dir   = tu_edpt_dir(ep_addr);
      TU_ASSERT(ep_num < ep_max);
      ep2drv[ep_num][ep_dir] = driver_id;
    } else if (desc_type == TUSB_DESC_INTERFACE) {
      TU_ASSERT(tu_desc_len(p_desc) >= sizeof(tusb_desc_interface_t));
      const tusb_desc_interface_t *desc_itf = (const tusb_desc_interface_t *)p_desc;
      if (desc_itf->bAlternateSetting == 0) {
        TU_ASSERT(desc_itf->bInterfaceNumber < itf_max);
        itf2drv[desc_itf->bInterfaceNumber] = driver_id;
      }
    }

    p_desc = tu_desc_next(p_desc);
  }
  return true;
}
