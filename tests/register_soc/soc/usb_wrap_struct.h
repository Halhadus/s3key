/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include_next "soc/usb_wrap_struct.h"
#define USB_WRAP (*(usb_wrap_dev_t *)(uintptr_t)0x60039000)
