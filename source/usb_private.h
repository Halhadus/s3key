/* Modified for S3Key: local ESP32-S3 implementation. */
/*
 * SPDX-FileCopyrightText: Copyright (c) 2022, Ha Thach (tinyusb.org)
 * SPDX-License-Identifier: MIT
 *
 */

#pragma once
#define TU_EDPT_STATE_BUSY 0x01u
#define TU_EDPT_STATE_STALLED 0x02u
#define TU_EDPT_STATE_CLAIMED 0x04u
#define TU_EDPT_STATE_RX_PENDING 0x08u
bool tu_edpt_validate(const tusb_desc_endpoint_t *endpoint,tusb_speed_t speed);
bool tu_bind_driver_to_ep_itf(uint8_t driver,uint8_t endpoints[][2],uint8_t interfaces[],uint8_t interface_count,uint8_t endpoint_count,const uint8_t *descriptor,uint16_t size);
bool tu_edpt_claim(volatile uint8_t *state,usb_mutex_t mutex);
bool tu_edpt_release(volatile uint8_t *state,usb_mutex_t mutex);
void usbd_edpt_rx_consume(uint8_t rhport,uint8_t endpoint);
TU_ATTR_ALWAYS_INLINE static inline bool tu_edpt_rx_buf_fits(const tusb_desc_endpoint_t *endpoint,uint16_t size,bool whole) {
    uint16_t packet=tu_edpt_packet_size(endpoint);return packet && packet<=size && (!whole || !(size&(packet-1)));
}
