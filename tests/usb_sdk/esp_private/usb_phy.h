/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#define USB_PHY_CTRL_OTG 0
#define USB_PHY_TARGET_INT 0
#define USB_OTG_MODE_DEVICE 0
#define USB_PHY_SPEED_FULL 0
typedef void *usb_phy_handle_t;
typedef struct { int controller,target,otg_mode,otg_speed; } usb_phy_config_t;
int usb_new_phy(const usb_phy_config_t *,usb_phy_handle_t *);
