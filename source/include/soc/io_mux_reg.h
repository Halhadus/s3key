/* Modified for S3Key: local ESP32-S3 implementation. */
/*
 * SPDX-FileCopyrightText: 2017-2021 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#include "soc/soc.h"

/* The following are the bit fields for PERIPHS_IO_MUX_x_U registers */
/* Output enable in sleep mode */
/* Pin used for wakeup from sleep */
/* Pulldown enable in sleep mode */
/* Pullup enable in sleep mode */
/* Input enable in sleep mode */
/* Drive strength in sleep mode */
/* Pulldown enable */
/* Pullup enable */
/* Input enable */
#define FUN_IE (BIT(9))
#define FUN_IE_M (FUN_IE_V << FUN_IE_S)
#define FUN_IE_V 1
#define FUN_IE_S 9
/* Drive strength */
/* Function select (possible values are defined for each pin as FUNC_pinname_function below) */
#define MCU_SEL 0x7
#define MCU_SEL_M (MCU_SEL_V << MCU_SEL_S)
#define MCU_SEL_V 0x7
#define MCU_SEL_S 12
/* Pin filter (Pulse width shorter than 2 clock cycles will be filtered out) */

#define PIN_INPUT_ENABLE(PIN_NAME)          SET_PERI_REG_MASK(PIN_NAME,FUN_IE)
#define PIN_INPUT_DISABLE(PIN_NAME)         CLEAR_PERI_REG_MASK(PIN_NAME,FUN_IE)
#define PIN_FUNC_SELECT(PIN_NAME, FUNC)     REG_SET_FIELD(PIN_NAME, MCU_SEL, FUNC)

#define IO_MUX_GPIO0_REG        PERIPHS_IO_MUX_GPIO0_U
#define IO_MUX_GPIO15_REG       PERIPHS_IO_MUX_XTAL_32K_P_U
#define IO_MUX_GPIO43_REG       PERIPHS_IO_MUX_U0TXD_U

#define PIN_FUNC_GPIO                               1
#define USB_INT_PHY0_DM_GPIO_NUM   19
#define USB_INT_PHY0_DP_GPIO_NUM   20

#define MAX_PAD_GPIO_NUM 48

#define REG_IO_MUX_BASE DR_REG_IO_MUX_BASE

#define PERIPHS_IO_MUX_GPIO0_U            (REG_IO_MUX_BASE +0x04)

#define PERIPHS_IO_MUX_XTAL_32K_P_U       (REG_IO_MUX_BASE +0x40)
#define FUNC_XTAL_32K_P_U0RTS                       2
#define FUNC_XTAL_32K_N_U0CTS                       2
#define FUNC_DAC_1_U1TXD                            2
#define FUNC_DAC_2_U1RXD                            2
#define FUNC_GPIO19_U1RTS                           2
#define FUNC_GPIO20_U1CTS                           2

#define PERIPHS_IO_MUX_U0TXD_U            (REG_IO_MUX_BASE +0xb0)
#define FUNC_U0TXD_U0TXD                            0
#define FUNC_U0RXD_U0RXD                            0
