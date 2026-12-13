/* Modified for S3Key: local ESP32-S3 implementation. */
/*
 * SPDX-FileCopyrightText: 2021-2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#include <stdint.h>
#include "soc/soc.h"
#ifdef __cplusplus
extern "C" {
#endif

/** UART_FIFO_REG register
 *  FIFO data register
 */
/** UART_RXFIFO_RD_BYTE : RO; bitpos: [7:0]; default: 0;
 *  UART(i) accesses FIFO via this register.
 */

/** UART_INT_RAW_REG register
 *  Raw interrupt status
 */
/** UART_RXFIFO_FULL_INT_RAW : R/WTC/SS; bitpos: [0]; default: 0;
 *  This interrupt raw bit turns to high level when receiver receives more data than
 *  what rxfifo_full_thrhd specifies.
 */
/** UART_TXFIFO_EMPTY_INT_RAW : R/WTC/SS; bitpos: [1]; default: 1;
 *  This interrupt raw bit turns to high level when the amount of data in Tx-FIFO is
 *  less than what txfifo_empty_thrhd specifies .
 */
/** UART_PARITY_ERR_INT_RAW : R/WTC/SS; bitpos: [2]; default: 0;
 *  This interrupt raw bit turns to high level when receiver detects a parity error in
 *  the data.
 */
/** UART_FRM_ERR_INT_RAW : R/WTC/SS; bitpos: [3]; default: 0;
 *  This interrupt raw bit turns to high level when receiver detects a data frame error
 *  .
 */
/** UART_RXFIFO_OVF_INT_RAW : R/WTC/SS; bitpos: [4]; default: 0;
 *  This interrupt raw bit turns to high level when receiver receives more data than
 *  the FIFO can store.
 */
/** UART_DSR_CHG_INT_RAW : R/WTC/SS; bitpos: [5]; default: 0;
 *  This interrupt raw bit turns to high level when receiver detects the edge change of
 *  DSRn signal.
 */
/** UART_CTS_CHG_INT_RAW : R/WTC/SS; bitpos: [6]; default: 0;
 *  This interrupt raw bit turns to high level when receiver detects the edge change of
 *  CTSn signal.
 */
/** UART_BRK_DET_INT_RAW : R/WTC/SS; bitpos: [7]; default: 0;
 *  This interrupt raw bit turns to high level when receiver detects a 0 after the stop
 *  bit.
 */
/** UART_RXFIFO_TOUT_INT_RAW : R/WTC/SS; bitpos: [8]; default: 0;
 *  This interrupt raw bit turns to high level when receiver takes more time than
 *  rx_tout_thrhd to receive a byte.
 */
/** UART_SW_XON_INT_RAW : R/WTC/SS; bitpos: [9]; default: 0;
 *  This interrupt raw bit turns to high level when receiver receives Xon char when
 *  uart_sw_flow_con_en is set to 1.
 */
/** UART_SW_XOFF_INT_RAW : R/WTC/SS; bitpos: [10]; default: 0;
 *  This interrupt raw bit turns to high level when receiver receives Xoff char when
 *  uart_sw_flow_con_en is set to 1.
 */
/** UART_GLITCH_DET_INT_RAW : R/WTC/SS; bitpos: [11]; default: 0;
 *  This interrupt raw bit turns to high level when receiver detects a glitch in the
 *  middle of a start bit.
 */
/** UART_TX_BRK_DONE_INT_RAW : R/WTC/SS; bitpos: [12]; default: 0;
 *  This interrupt raw bit turns to high level when transmitter completes  sending
 *  NULL characters, after all data in Tx-FIFO are sent.
 */
/** UART_TX_BRK_IDLE_DONE_INT_RAW : R/WTC/SS; bitpos: [13]; default: 0;
 *  This interrupt raw bit turns to high level when transmitter has kept the shortest
 *  duration after sending the  last data.
 */
/** UART_TX_DONE_INT_RAW : R/WTC/SS; bitpos: [14]; default: 0;
 *  This interrupt raw bit turns to high level when transmitter has send out all data
 *  in FIFO.
 */
/** UART_RS485_PARITY_ERR_INT_RAW : R/WTC/SS; bitpos: [15]; default: 0;
 *  This interrupt raw bit turns to high level when receiver detects a parity error
 *  from the echo of transmitter in rs485 mode.
 */
/** UART_RS485_FRM_ERR_INT_RAW : R/WTC/SS; bitpos: [16]; default: 0;
 *  This interrupt raw bit turns to high level when receiver detects a data frame error
 *  from the echo of transmitter in rs485 mode.
 */
/** UART_RS485_CLASH_INT_RAW : R/WTC/SS; bitpos: [17]; default: 0;
 *  This interrupt raw bit turns to high level when detects a clash between transmitter
 *  and receiver in rs485 mode.
 */
/** UART_AT_CMD_CHAR_DET_INT_RAW : R/WTC/SS; bitpos: [18]; default: 0;
 *  This interrupt raw bit turns to high level when receiver detects the configured
 *  at_cmd char.
 */
/** UART_WAKEUP_INT_RAW : R/WTC/SS; bitpos: [19]; default: 0;
 *  This interrupt raw bit turns to high level when input rxd edge changes more times
 *  than what reg_active_threshold specifies in light sleeping mode.
 */

/** UART_INT_ST_REG register
 *  Masked interrupt status
 */
/** UART_RXFIFO_FULL_INT_ST : RO; bitpos: [0]; default: 0;
 *  This is the status bit for rxfifo_full_int_raw when rxfifo_full_int_ena is set to 1.
 */
/** UART_TXFIFO_EMPTY_INT_ST : RO; bitpos: [1]; default: 0;
 *  This is the status bit for  txfifo_empty_int_raw  when txfifo_empty_int_ena is set
 *  to 1.
 */
/** UART_PARITY_ERR_INT_ST : RO; bitpos: [2]; default: 0;
 *  This is the status bit for parity_err_int_raw when parity_err_int_ena is set to 1.
 */
/** UART_FRM_ERR_INT_ST : RO; bitpos: [3]; default: 0;
 *  This is the status bit for frm_err_int_raw when frm_err_int_ena is set to 1.
 */
/** UART_RXFIFO_OVF_INT_ST : RO; bitpos: [4]; default: 0;
 *  This is the status bit for rxfifo_ovf_int_raw when rxfifo_ovf_int_ena is set to 1.
 */
/** UART_DSR_CHG_INT_ST : RO; bitpos: [5]; default: 0;
 *  This is the status bit for dsr_chg_int_raw when dsr_chg_int_ena is set to 1.
 */
/** UART_CTS_CHG_INT_ST : RO; bitpos: [6]; default: 0;
 *  This is the status bit for cts_chg_int_raw when cts_chg_int_ena is set to 1.
 */
/** UART_BRK_DET_INT_ST : RO; bitpos: [7]; default: 0;
 *  This is the status bit for brk_det_int_raw when brk_det_int_ena is set to 1.
 */
/** UART_RXFIFO_TOUT_INT_ST : RO; bitpos: [8]; default: 0;
 *  This is the status bit for rxfifo_tout_int_raw when rxfifo_tout_int_ena is set to 1.
 */
/** UART_SW_XON_INT_ST : RO; bitpos: [9]; default: 0;
 *  This is the status bit for sw_xon_int_raw when sw_xon_int_ena is set to 1.
 */
/** UART_SW_XOFF_INT_ST : RO; bitpos: [10]; default: 0;
 *  This is the status bit for sw_xoff_int_raw when sw_xoff_int_ena is set to 1.
 */
/** UART_GLITCH_DET_INT_ST : RO; bitpos: [11]; default: 0;
 *  This is the status bit for glitch_det_int_raw when glitch_det_int_ena is set to 1.
 */
/** UART_TX_BRK_DONE_INT_ST : RO; bitpos: [12]; default: 0;
 *  This is the status bit for tx_brk_done_int_raw when tx_brk_done_int_ena is set to 1.
 */
/** UART_TX_BRK_IDLE_DONE_INT_ST : RO; bitpos: [13]; default: 0;
 *  This is the status bit for tx_brk_idle_done_int_raw when tx_brk_idle_done_int_ena
 *  is set to 1.
 */
/** UART_TX_DONE_INT_ST : RO; bitpos: [14]; default: 0;
 *  This is the status bit for tx_done_int_raw when tx_done_int_ena is set to 1.
 */
/** UART_RS485_PARITY_ERR_INT_ST : RO; bitpos: [15]; default: 0;
 *  This is the status bit for rs485_parity_err_int_raw when rs485_parity_int_ena is
 *  set to 1.
 */
/** UART_RS485_FRM_ERR_INT_ST : RO; bitpos: [16]; default: 0;
 *  This is the status bit for rs485_frm_err_int_raw when rs485_fm_err_int_ena is set
 *  to 1.
 */
/** UART_RS485_CLASH_INT_ST : RO; bitpos: [17]; default: 0;
 *  This is the status bit for rs485_clash_int_raw when rs485_clash_int_ena is set to 1.
 */
/** UART_AT_CMD_CHAR_DET_INT_ST : RO; bitpos: [18]; default: 0;
 *  This is the status bit for at_cmd_det_int_raw when at_cmd_char_det_int_ena is set
 *  to 1.
 */
/** UART_WAKEUP_INT_ST : RO; bitpos: [19]; default: 0;
 *  This is the status bit for uart_wakeup_int_raw when uart_wakeup_int_ena is set to 1.
 */

/** UART_INT_ENA_REG register
 *  Interrupt enable bits
 */
/** UART_RXFIFO_FULL_INT_ENA : R/W; bitpos: [0]; default: 0;
 *  This is the enable bit for rxfifo_full_int_st register.
 */
/** UART_TXFIFO_EMPTY_INT_ENA : R/W; bitpos: [1]; default: 0;
 *  This is the enable bit for txfifo_empty_int_st register.
 */
/** UART_PARITY_ERR_INT_ENA : R/W; bitpos: [2]; default: 0;
 *  This is the enable bit for parity_err_int_st register.
 */
/** UART_FRM_ERR_INT_ENA : R/W; bitpos: [3]; default: 0;
 *  This is the enable bit for frm_err_int_st register.
 */
/** UART_RXFIFO_OVF_INT_ENA : R/W; bitpos: [4]; default: 0;
 *  This is the enable bit for rxfifo_ovf_int_st register.
 */
/** UART_DSR_CHG_INT_ENA : R/W; bitpos: [5]; default: 0;
 *  This is the enable bit for dsr_chg_int_st register.
 */
/** UART_CTS_CHG_INT_ENA : R/W; bitpos: [6]; default: 0;
 *  This is the enable bit for cts_chg_int_st register.
 */
/** UART_BRK_DET_INT_ENA : R/W; bitpos: [7]; default: 0;
 *  This is the enable bit for brk_det_int_st register.
 */
/** UART_RXFIFO_TOUT_INT_ENA : R/W; bitpos: [8]; default: 0;
 *  This is the enable bit for rxfifo_tout_int_st register.
 */
/** UART_SW_XON_INT_ENA : R/W; bitpos: [9]; default: 0;
 *  This is the enable bit for sw_xon_int_st register.
 */
/** UART_SW_XOFF_INT_ENA : R/W; bitpos: [10]; default: 0;
 *  This is the enable bit for sw_xoff_int_st register.
 */
/** UART_GLITCH_DET_INT_ENA : R/W; bitpos: [11]; default: 0;
 *  This is the enable bit for glitch_det_int_st register.
 */
/** UART_TX_BRK_DONE_INT_ENA : R/W; bitpos: [12]; default: 0;
 *  This is the enable bit for tx_brk_done_int_st register.
 */
/** UART_TX_BRK_IDLE_DONE_INT_ENA : R/W; bitpos: [13]; default: 0;
 *  This is the enable bit for tx_brk_idle_done_int_st register.
 */
/** UART_TX_DONE_INT_ENA : R/W; bitpos: [14]; default: 0;
 *  This is the enable bit for tx_done_int_st register.
 */
/** UART_RS485_PARITY_ERR_INT_ENA : R/W; bitpos: [15]; default: 0;
 *  This is the enable bit for rs485_parity_err_int_st register.
 */
/** UART_RS485_FRM_ERR_INT_ENA : R/W; bitpos: [16]; default: 0;
 *  This is the enable bit for rs485_parity_err_int_st register.
 */
/** UART_RS485_CLASH_INT_ENA : R/W; bitpos: [17]; default: 0;
 *  This is the enable bit for rs485_clash_int_st register.
 */
/** UART_AT_CMD_CHAR_DET_INT_ENA : R/W; bitpos: [18]; default: 0;
 *  This is the enable bit for at_cmd_char_det_int_st register.
 */
/** UART_WAKEUP_INT_ENA : R/W; bitpos: [19]; default: 0;
 *  This is the enable bit for uart_wakeup_int_st register.
 */

/** UART_INT_CLR_REG register
 *  Interrupt clear bits
 */
/** UART_RXFIFO_FULL_INT_CLR : WT; bitpos: [0]; default: 0;
 *  Set this bit to clear the rxfifo_full_int_raw interrupt.
 */
/** UART_TXFIFO_EMPTY_INT_CLR : WT; bitpos: [1]; default: 0;
 *  Set this bit to clear txfifo_empty_int_raw interrupt.
 */
/** UART_PARITY_ERR_INT_CLR : WT; bitpos: [2]; default: 0;
 *  Set this bit to clear parity_err_int_raw interrupt.
 */
/** UART_FRM_ERR_INT_CLR : WT; bitpos: [3]; default: 0;
 *  Set this bit to clear frm_err_int_raw interrupt.
 */
/** UART_RXFIFO_OVF_INT_CLR : WT; bitpos: [4]; default: 0;
 *  Set this bit to clear rxfifo_ovf_int_raw interrupt.
 */
/** UART_DSR_CHG_INT_CLR : WT; bitpos: [5]; default: 0;
 *  Set this bit to clear the dsr_chg_int_raw interrupt.
 */
/** UART_CTS_CHG_INT_CLR : WT; bitpos: [6]; default: 0;
 *  Set this bit to clear the cts_chg_int_raw interrupt.
 */
/** UART_BRK_DET_INT_CLR : WT; bitpos: [7]; default: 0;
 *  Set this bit to clear the brk_det_int_raw interrupt.
 */
/** UART_RXFIFO_TOUT_INT_CLR : WT; bitpos: [8]; default: 0;
 *  Set this bit to clear the rxfifo_tout_int_raw interrupt.
 */
/** UART_SW_XON_INT_CLR : WT; bitpos: [9]; default: 0;
 *  Set this bit to clear the sw_xon_int_raw interrupt.
 */
/** UART_SW_XOFF_INT_CLR : WT; bitpos: [10]; default: 0;
 *  Set this bit to clear the sw_xoff_int_raw interrupt.
 */
/** UART_GLITCH_DET_INT_CLR : WT; bitpos: [11]; default: 0;
 *  Set this bit to clear the glitch_det_int_raw interrupt.
 */
/** UART_TX_BRK_DONE_INT_CLR : WT; bitpos: [12]; default: 0;
 *  Set this bit to clear the tx_brk_done_int_raw interrupt..
 */
/** UART_TX_BRK_IDLE_DONE_INT_CLR : WT; bitpos: [13]; default: 0;
 *  Set this bit to clear the tx_brk_idle_done_int_raw interrupt.
 */
/** UART_TX_DONE_INT_CLR : WT; bitpos: [14]; default: 0;
 *  Set this bit to clear the tx_done_int_raw interrupt.
 */
/** UART_RS485_PARITY_ERR_INT_CLR : WT; bitpos: [15]; default: 0;
 *  Set this bit to clear the rs485_parity_err_int_raw interrupt.
 */
/** UART_RS485_FRM_ERR_INT_CLR : WT; bitpos: [16]; default: 0;
 *  Set this bit to clear the rs485_frm_err_int_raw interrupt.
 */
/** UART_RS485_CLASH_INT_CLR : WT; bitpos: [17]; default: 0;
 *  Set this bit to clear the rs485_clash_int_raw interrupt.
 */
/** UART_AT_CMD_CHAR_DET_INT_CLR : WT; bitpos: [18]; default: 0;
 *  Set this bit to clear the at_cmd_char_det_int_raw interrupt.
 */
/** UART_WAKEUP_INT_CLR : WT; bitpos: [19]; default: 0;
 *  Set this bit to clear the uart_wakeup_int_raw interrupt.
 */

/** UART_CLKDIV_REG register
 *  Clock divider configuration
 */
/** UART_CLKDIV : R/W; bitpos: [11:0]; default: 694;
 *  The integral part of the frequency divider factor.
 */
#define UART_CLKDIV_V  0x00000FFFU
/** UART_CLKDIV_FRAG : R/W; bitpos: [23:20]; default: 0;
 *  The decimal part of the frequency divider factor.
 */

/** UART_RX_FILT_REG register
 *  Rx Filter configuration
 */
/** UART_GLITCH_FILT : R/W; bitpos: [7:0]; default: 8;
 *  when input pulse width is lower than this value, the pulse is ignored.
 */
/** UART_GLITCH_FILT_EN : R/W; bitpos: [8]; default: 0;
 *  Set this bit to enable Rx signal filter.
 */

/** UART_STATUS_REG register
 *  UART status register
 */
/** UART_RXFIFO_CNT : RO; bitpos: [9:0]; default: 0;
 *  Stores the byte number of valid data in Rx-FIFO.
 */
/** UART_DSRN : RO; bitpos: [13]; default: 0;
 *  The register represent the level value of the internal uart dsr signal.
 */
/** UART_CTSN : RO; bitpos: [14]; default: 1;
 *  This register represent the level value of the internal uart cts signal.
 */
/** UART_RXD : RO; bitpos: [15]; default: 1;
 *  This register represent the  level value of the internal uart rxd signal.
 */
/** UART_TXFIFO_CNT : RO; bitpos: [25:16]; default: 0;
 *  Stores the byte number of data in Tx-FIFO.
 */
/** UART_DTRN : RO; bitpos: [29]; default: 1;
 *  This bit represents the level of the internal uart dtr signal.
 */
/** UART_RTSN : RO; bitpos: [30]; default: 1;
 *  This bit represents the level of the internal uart rts signal.
 */
/** UART_TXD : RO; bitpos: [31]; default: 1;
 *  This bit represents the  level of the internal uart txd signal.
 */

/** UART_CONF0_REG register
 *  a
 */
/** UART_PARITY : R/W; bitpos: [0]; default: 0;
 *  This register is used to configure the parity check mode.
 */
/** UART_PARITY_EN : R/W; bitpos: [1]; default: 0;
 *  Set this bit to enable uart parity check.
 */
/** UART_BIT_NUM : R/W; bitpos: [3:2]; default: 3;
 *  This register is used to set the length of data.
 */
/** UART_STOP_BIT_NUM : R/W; bitpos: [5:4]; default: 1;
 *  This register is used to set the length of  stop bit.
 */
/** UART_SW_RTS : R/W; bitpos: [6]; default: 0;
 *  This register is used to configure the software rts signal which is used in
 *  software flow control.
 */
/** UART_SW_DTR : R/W; bitpos: [7]; default: 0;
 *  This register is used to configure the software dtr signal which is used in
 *  software flow control.
 */
/** UART_TXD_BRK : R/W; bitpos: [8]; default: 0;
 *  Set this bit to enable transmitter to  send NULL when the process of sending data
 *  is done.
 */
/** UART_IRDA_DPLX : R/W; bitpos: [9]; default: 0;
 *  Set this bit to enable IrDA loopback mode.
 */
/** UART_IRDA_TX_EN : R/W; bitpos: [10]; default: 0;
 *  This is the start enable bit for IrDA transmitter.
 */
/** UART_IRDA_WCTL : R/W; bitpos: [11]; default: 0;
 *  1'h1: The IrDA transmitter's 11th bit is the same as 10th bit. 1'h0: Set IrDA
 *  transmitter's 11th bit to 0.
 */
/** UART_IRDA_TX_INV : R/W; bitpos: [12]; default: 0;
 *  Set this bit to invert the level of  IrDA transmitter.
 */
/** UART_IRDA_RX_INV : R/W; bitpos: [13]; default: 0;
 *  Set this bit to invert the level of IrDA receiver.
 */
/** UART_LOOPBACK : R/W; bitpos: [14]; default: 0;
 *  Set this bit to enable uart loopback test mode.
 */
/** UART_TX_FLOW_EN : R/W; bitpos: [15]; default: 0;
 *  Set this bit to enable flow control function for transmitter.
 */
/** UART_IRDA_EN : R/W; bitpos: [16]; default: 0;
 *  Set this bit to enable IrDA protocol.
 */
/** UART_RXFIFO_RST : R/W; bitpos: [17]; default: 0;
 *  Set this bit to reset the uart receive-FIFO.
 */
/** UART_TXFIFO_RST : R/W; bitpos: [18]; default: 0;
 *  Set this bit to reset the uart transmit-FIFO.
 */
/** UART_RXD_INV : R/W; bitpos: [19]; default: 0;
 *  Set this bit to inverse the level value of uart rxd signal.
 */
/** UART_CTS_INV : R/W; bitpos: [20]; default: 0;
 *  Set this bit to inverse the level value of uart cts signal.
 */
/** UART_DSR_INV : R/W; bitpos: [21]; default: 0;
 *  Set this bit to inverse the level value of uart dsr signal.
 */
/** UART_TXD_INV : R/W; bitpos: [22]; default: 0;
 *  Set this bit to inverse the level value of uart txd signal.
 */
/** UART_RTS_INV : R/W; bitpos: [23]; default: 0;
 *  Set this bit to inverse the level value of uart rts signal.
 */
/** UART_DTR_INV : R/W; bitpos: [24]; default: 0;
 *  Set this bit to inverse the level value of uart dtr signal.
 */
/** UART_CLK_EN : R/W; bitpos: [25]; default: 0;
 *  1'h1: Force clock on for register. 1'h0: Support clock only when application writes
 *  registers.
 */
/** UART_ERR_WR_MASK : R/W; bitpos: [26]; default: 0;
 *  1'h1: Receiver stops storing data into FIFO when data is wrong. 1'h0: Receiver
 *  stores the data even if the  received data is wrong.
 */
/** UART_AUTOBAUD_EN : R/W; bitpos: [27]; default: 0;
 *  This is the enable bit for detecting baudrate.
 */
/** UART_MEM_CLK_EN : R/W; bitpos: [28]; default: 1;
 *  UART memory clock gate enable signal.
 */

/** UART_CONF1_REG register
 *  Configuration register 1
 */
/** UART_RXFIFO_FULL_THRHD : R/W; bitpos: [9:0]; default: 96;
 *  It will produce rxfifo_full_int interrupt when receiver receives more data than
 *  this register value.
 */
/** UART_TXFIFO_EMPTY_THRHD : R/W; bitpos: [19:10]; default: 96;
 *  It will produce txfifo_empty_int interrupt when the data amount in Tx-FIFO is less
 *  than this register value.
 */
/** UART_DIS_RX_DAT_OVF : R/W; bitpos: [20]; default: 0;
 *  Disable UART Rx data overflow detect.
 */
/** UART_RX_TOUT_FLOW_DIS : R/W; bitpos: [21]; default: 0;
 *  Set this bit to stop accumulating idle_cnt when hardware flow control works.
 */
/** UART_RX_FLOW_EN : R/W; bitpos: [22]; default: 0;
 *  This is the flow enable bit for UART receiver.
 */
/** UART_RX_TOUT_EN : R/W; bitpos: [23]; default: 0;
 *  This is the enable bit for uart receiver's timeout function.
 */

/** UART_LOWPULSE_REG register
 *  Autobaud minimum low pulse duration register
 */
/** UART_LOWPULSE_MIN_CNT : RO; bitpos: [11:0]; default: 4095;
 *  This register stores the value of the minimum duration time of the low level pulse.
 *  It is used in baud rate-detect process.
 */

/** UART_HIGHPULSE_REG register
 *  Autobaud minimum high pulse duration register
 */
/** UART_HIGHPULSE_MIN_CNT : RO; bitpos: [11:0]; default: 4095;
 *  This register stores  the value of the maximum duration time for the high level
 *  pulse. It is used in baud rate-detect process.
 */

/** UART_RXD_CNT_REG register
 *  Autobaud edge change count register
 */
/** UART_RXD_EDGE_CNT : RO; bitpos: [9:0]; default: 0;
 *  This register stores the count of rxd edge change. It is used in baud rate-detect
 *  process.
 */

/** UART_FLOW_CONF_REG register
 *  Software flow-control configuration
 */
#define UART_FLOW_CONF_REG(i) (REG_UART_BASE(i) + 0x34)
/** UART_SW_FLOW_CON_EN : R/W; bitpos: [0]; default: 0;
 *  Set this bit to enable software flow control. It is used with register sw_xon or
 *  sw_xoff.
 */
#define UART_SW_FLOW_CON_EN    (BIT(0))
#define UART_SW_FLOW_CON_EN_M  (UART_SW_FLOW_CON_EN_V << UART_SW_FLOW_CON_EN_S)
#define UART_SW_FLOW_CON_EN_V  0x00000001U
#define UART_SW_FLOW_CON_EN_S  0
/** UART_XONOFF_DEL : R/W; bitpos: [1]; default: 0;
 *  Set this bit to remove flow control char from the received data.
 */
/** UART_FORCE_XON : R/W; bitpos: [2]; default: 0;
 *  Set this bit to enable the transmitter to go on sending data.
 */
#define UART_FORCE_XON    (BIT(2))
#define UART_FORCE_XON_M  (UART_FORCE_XON_V << UART_FORCE_XON_S)
#define UART_FORCE_XON_V  0x00000001U
#define UART_FORCE_XON_S  2
/** UART_FORCE_XOFF : R/W; bitpos: [3]; default: 0;
 *  Set this bit to stop the  transmitter from sending data.
 */
#define UART_FORCE_XOFF    (BIT(3))
#define UART_FORCE_XOFF_M  (UART_FORCE_XOFF_V << UART_FORCE_XOFF_S)
#define UART_FORCE_XOFF_V  0x00000001U
#define UART_FORCE_XOFF_S  3
/** UART_SEND_XON : R/W/SS/SC; bitpos: [4]; default: 0;
 *  Set this bit to send Xon char. It is cleared by hardware automatically.
 */
/** UART_SEND_XOFF : R/W/SS/SC; bitpos: [5]; default: 0;
 *  Set this bit to send Xoff char. It is cleared by hardware automatically.
 */

/** UART_SLEEP_CONF_REG register
 *  Sleep-mode configuration
 */
/** UART_ACTIVE_THRESHOLD : R/W; bitpos: [9:0]; default: 240;
 *  The uart is activated from light sleeping mode when the input rxd edge changes more
 *  times than this register value.
 */

/** UART_SWFC_CONF0_REG register
 *  Software flow-control character configuration
 */
/** UART_XOFF_THRESHOLD : R/W; bitpos: [9:0]; default: 224;
 *  When the data amount in Rx-FIFO is more than this register value with
 *  uart_sw_flow_con_en set to 1, it will send a Xoff char.
 */
/** UART_XOFF_CHAR : R/W; bitpos: [17:10]; default: 19;
 *  This register stores the Xoff flow control char.
 */

/** UART_SWFC_CONF1_REG register
 *  Software flow-control character configuration
 */
/** UART_XON_THRESHOLD : R/W; bitpos: [9:0]; default: 0;
 *  When the data amount in Rx-FIFO is less than this register value with
 *  uart_sw_flow_con_en set to 1, it will send a Xon char.
 */
/** UART_XON_CHAR : R/W; bitpos: [17:10]; default: 17;
 *  This register stores the Xon flow control char.
 */

/** UART_TXBRK_CONF_REG register
 *  Tx Break character configuration
 */
/** UART_TX_BRK_NUM : R/W; bitpos: [7:0]; default: 10;
 *  This register is used to configure the number of 0 to be sent after the process of
 *  sending data is done. It is active when txd_brk is set to 1.
 */

/** UART_IDLE_CONF_REG register
 *  Frame-end idle configuration
 */
/** UART_RX_IDLE_THRHD : R/W; bitpos: [9:0]; default: 256;
 *  It will produce frame end signal when receiver takes more time to receive one byte
 *  data than this register value.
 */
/** UART_TX_IDLE_NUM : R/W; bitpos: [19:10]; default: 256;
 *  This register is used to configure the duration time between transfers.
 */

/** UART_RS485_CONF_REG register
 *  RS485 mode configuration
 */
/** UART_RS485_EN : R/W; bitpos: [0]; default: 0;
 *  Set this bit to choose the rs485 mode.
 */
/** UART_DL0_EN : R/W; bitpos: [1]; default: 0;
 *  Set this bit to delay the stop bit by 1 bit.
 */
/** UART_DL1_EN : R/W; bitpos: [2]; default: 0;
 *  Set this bit to delay the stop bit by 1 bit.
 */
/** UART_RS485TX_RX_EN : R/W; bitpos: [3]; default: 0;
 *  Set this bit to enable receiver could receive data when the transmitter is
 *  transmitting data in rs485 mode.
 */
/** UART_RS485RXBY_TX_EN : R/W; bitpos: [4]; default: 0;
 *  1'h1: enable rs485 transmitter to send data when rs485 receiver line is busy.
 */
/** UART_RS485_RX_DLY_NUM : R/W; bitpos: [5]; default: 0;
 *  This register is used to delay the receiver's internal data signal.
 */
/** UART_RS485_TX_DLY_NUM : R/W; bitpos: [9:6]; default: 0;
 *  This register is used to delay the transmitter's internal data signal.
 */

/** UART_AT_CMD_PRECNT_REG register
 *  Pre-sequence timing configuration
 */
/** UART_PRE_IDLE_NUM : R/W; bitpos: [15:0]; default: 2305;
 *  This register is used to configure the idle duration time before the first at_cmd
 *  is received by receiver.
 */

/** UART_AT_CMD_POSTCNT_REG register
 *  Post-sequence timing configuration
 */
/** UART_POST_IDLE_NUM : R/W; bitpos: [15:0]; default: 2305;
 *  This register is used to configure the duration time between the last at_cmd and
 *  the next data.
 */

/** UART_AT_CMD_GAPTOUT_REG register
 *  Timeout configuration
 */
/** UART_RX_GAP_TOUT : R/W; bitpos: [15:0]; default: 11;
 *  This register is used to configure the duration time between the at_cmd chars.
 */

/** UART_AT_CMD_CHAR_REG register
 *  AT escape sequence detection configuration
 */
/** UART_AT_CMD_CHAR : R/W; bitpos: [7:0]; default: 43;
 *  This register is used to configure the content of at_cmd char.
 */
/** UART_CHAR_NUM : R/W; bitpos: [15:8]; default: 3;
 *  This register is used to configure the num of continuous at_cmd chars received by
 *  receiver.
 */

/** UART_MEM_CONF_REG register
 *  UART threshold and allocation configuration
 */
/** UART_RX_SIZE : R/W; bitpos: [3:1]; default: 1;
 *  This register is used to configure the amount of mem allocated for receive-FIFO.
 *  The default number is 128 bytes.
 */
/** UART_TX_SIZE : R/W; bitpos: [6:4]; default: 1;
 *  This register is used to configure the amount of mem allocated for transmit-FIFO.
 *  The default number is 128 bytes.
 */
/** UART_RX_FLOW_THRHD : R/W; bitpos: [16:7]; default: 0;
 *  This register is used to configure the maximum amount of data that can be received
 *  when hardware flow control works.
 */
/** UART_RX_TOUT_THRHD : R/W; bitpos: [26:17]; default: 10;
 *  This register is used to configure the threshold time that receiver takes to
 *  receive one byte. The rxfifo_tout_int interrupt will be trigger when the receiver
 *  takes more time to receive one byte with rx_tout_en set to 1.
 */
#define UART_RX_TOUT_THRHD_V  0x000003FFU
/** UART_MEM_FORCE_PD : R/W; bitpos: [27]; default: 0;
 *  Set this bit to force power down UART memory.
 */
/** UART_MEM_FORCE_PU : R/W; bitpos: [28]; default: 0;
 *  Set this bit to force power up UART memory.
 */

/** UART_MEM_TX_STATUS_REG register
 *  Tx-FIFO write and read offset address.
 */
/** UART_APB_TX_WADDR : RO; bitpos: [9:0]; default: 0;
 *  This register stores the offset address in Tx-FIFO when software writes Tx-FIFO via
 *  APB.
 */
/** UART_TX_RADDR : RO; bitpos: [20:11]; default: 0;
 *  This register stores the offset address in Tx-FIFO when Tx-FSM reads data via
 *  Tx-FIFO_Ctrl.
 */

/** UART_MEM_RX_STATUS_REG register
 *  Rx-FIFO write and read offset address.
 */
/** UART_APB_RX_RADDR : RO; bitpos: [9:0]; default: 512;
 *  This register stores the offset address in RX-FIFO when software reads data from
 *  Rx-FIFO via APB. UART0 is 10'h200. UART1 is 10'h280. UART2 is 10'h300.
 */
/** UART_RX_WADDR : RO; bitpos: [20:11]; default: 512;
 *  This register stores the offset address in Rx-FIFO when Rx-FIFO_Ctrl writes
 *  Rx-FIFO. UART0 is 10'h200. UART1 is 10'h280. UART2 is 10'h300.
 */

/** UART_FSM_STATUS_REG register
 *  UART transmit and receive status.
 */
#define UART_FSM_STATUS_REG(i) (REG_UART_BASE(i) + 0x6c)
/** UART_ST_URX_OUT : RO; bitpos: [3:0]; default: 0;
 *  This is the status register of receiver.
 */
/** UART_ST_UTX_OUT : RO; bitpos: [7:4]; default: 0;
 *  This is the status register of transmitter.
 */
#define UART_ST_UTX_OUT    0x0000000FU
#define UART_ST_UTX_OUT_M  (UART_ST_UTX_OUT_V << UART_ST_UTX_OUT_S)
#define UART_ST_UTX_OUT_V  0x0000000FU
#define UART_ST_UTX_OUT_S  4

/** UART_POSPULSE_REG register
 *  Autobaud high pulse register
 */
/** UART_POSEDGE_MIN_CNT : RO; bitpos: [11:0]; default: 4095;
 *  This register stores the minimal input clock count between two positive edges. It
 *  is used in boudrate-detect process.
 */

/** UART_NEGPULSE_REG register
 *  Autobaud low pulse register
 */
/** UART_NEGEDGE_MIN_CNT : RO; bitpos: [11:0]; default: 4095;
 *  This register stores the minimal input clock count between two negative edges. It
 *  is used in boudrate-detect process.
 */

/** UART_CLK_CONF_REG register
 *  UART core clock configuration
 */
/** UART_SCLK_DIV_B : R/W; bitpos: [5:0]; default: 0;
 *  The  denominator of the frequency divider factor.
 */
/** UART_SCLK_DIV_A : R/W; bitpos: [11:6]; default: 0;
 *  The numerator of the frequency divider factor.
 */
/** UART_SCLK_DIV_NUM : R/W; bitpos: [19:12]; default: 1;
 *  The integral part of the frequency divider factor.
 */
#define UART_SCLK_DIV_NUM_V  0x000000FFU
/** UART_SCLK_SEL : R/W; bitpos: [21:20]; default: 3;
 *  UART clock source select. 1: 80Mhz, 2: 8Mhz, 3: XTAL.
 */
/** UART_SCLK_EN : R/W; bitpos: [22]; default: 1;
 *  Set this bit to enable UART Tx/Rx clock.
 */
/** UART_RST_CORE : R/W; bitpos: [23]; default: 0;
 *  Write 1 then write 0 to this bit, reset UART Tx/Rx.
 */
/** UART_TX_SCLK_EN : R/W; bitpos: [24]; default: 1;
 *  Set this bit to enable UART Tx clock.
 */
/** UART_RX_SCLK_EN : R/W; bitpos: [25]; default: 1;
 *  Set this bit to enable UART Rx clock.
 */
/** UART_TX_RST_CORE : R/W; bitpos: [26]; default: 0;
 *  Write 1 then write 0 to this bit, reset UART Tx.
 */
/** UART_RX_RST_CORE : R/W; bitpos: [27]; default: 0;
 *  Write 1 then write 0 to this bit, reset UART Rx.
 */

/** UART_DATE_REG register
 *  UART Version register
 */
/** UART_DATE : R/W; bitpos: [31:0]; default: 33587824;
 *  This is the version register.
 */

/** UART_ID_REG register
 *  UART ID register
 */
/** UART_ID : R/W; bitpos: [29:0]; default: 1280;
 *  This register is used to configure the uart_id.
 */
/** UART_HIGH_SPEED : R/W; bitpos: [30]; default: 1;
 *  This bit used to select synchronize mode. 1: Registers are auto synchronized into
 *  UART Core clock and UART core should be keep the same with APB clock. 0: After
 *  configure registers, software needs to write 1 to UART_REG_UPDATE to synchronize
 *  registers.
 */
/** UART_REG_UPDATE : R/W/SC; bitpos: [31]; default: 0;
 *  Software write 1 would synchronize registers into UART Core clock domain and would
 *  be cleared by hardware after synchronization is done.
 */

#ifdef __cplusplus
}
#endif
