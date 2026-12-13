/* Modified for S3Key: local ESP32-S3 implementation. */
/*
 * SPDX-FileCopyrightText: Copyright (c) 2024, Ha Thach (tinyusb.org)
 * SPDX-License-Identifier: MIT
 */
/** <h2><center>&copy; Copyright (c) 2019 STMicroelectronics.
  * All rights reserved.</center></h2>
  *
  * This software component is licensed by ST under BSD 3-Clause license,
  * the "License"; You may not use this file except in compliance with the
  * License. You may obtain a copy of the License at:
  *                        opensource.org/licenses/BSD-3-Clause
  */

#ifndef TUSB_DWC2_TYPES_H_
#define TUSB_DWC2_TYPES_H_

#include "stdint.h"

// Controller
typedef struct
{
  uintptr_t reg_base;
  uint32_t  irqnum;
  uint8_t   ep_count;
  uint8_t   ep_in_count;
  uint16_t  otg_dfifo_depth; // total SPRAM in 32-bit words = ghwcfg3.dfifo_depth + EP_LOC_CNT
}dwc2_controller_t;

// DWC OTG HW Release versions
#define DWC2_CORE_REV_3_00a   0x4f54300a
#define DWC2_CORE_REV_3_10a   0x4f54310a
#define DWC2_CORE_REV_4_20a   0x4f54420a
#define DWC2_CORE_REV_MASK    0x0000ffff

// DWC OTG HW Core ID
#define DWC2_OTG_ID           0x4f540000
#define DWC2_FS_IOT_ID        0x55310000
#define DWC2_HS_IOT_ID        0x55320000

enum {
  GOTGCTL_OTG_VERSION_1_3 = 0,
  GOTGCTL_OTG_VERSION_2_0 = 1,
};

enum {
  GUSBCFG_PHYSEL_HIGHSPEED = 0,
  GUSBCFG_PHYSEL_FULLSPEED = 1,
};

enum {
  GUSBCFG_PHYHS_UTMI = 0,
  GUSBCFG_PHYHS_ULPI = 1,
};

enum {
  GHWCFG2_OPMODE_HNP_SRP         = 0,
  GHWCFG2_OPMODE_SRP             = 1,
  GHWCFG2_OPMODE_NON_HNP_NON_SRP = 2,
  GHWCFG2_OPMODE_SRP_DEVICE      = 3,
  GHWCFFG2_OPMODE_NON_OTG_DEVICE = 4,
  GHWCFG2_OPMODE_SRP_HOST        = 5,
  GHWCFG2_OPMODE_NON_OTG_HOST    = 6,
};
enum {
  GHWCFG2_ARCH_SLAVE_ONLY   = 0,
  GHWCFG2_ARCH_EXTERNAL_DMA = 1,
  GHWCFG2_ARCH_INTERNAL_DMA = 2,
};

enum {
  GHWCFG2_HSPHY_NOT_SUPPORTED = 0,
  GHWCFG2_HSPHY_UTMI          = 1, // internal PHY (mostly)
  GHWCFG2_HSPHY_ULPI          = 2, // external PHY (mostly)
  GHWCFG2_HSPHY_UTMI_ULPI     = 3, // both

};

enum {
  GHWCFG2_FSPHY_NOT_SUPPORTED = 0,
  GHWCFG2_FSPHY_DEDICATED     = 1, // have dedicated FS PHY
  GHWCFG2_FSPHY_UTMI          = 2, // shared with UTMI+
  GHWCFG2_FSPHY_ULPI          = 3, // shared with ULPI
};

enum {
  GHWCFFG4_PHY_DATA_WIDTH_8    = 0,
  GHWCFFG4_PHY_DATA_WIDTH_16   = 1,
  GHWCFFG4_PHY_DATA_WIDTH_8_16 = 2, // software selectable
};

enum {
  HPRT_SPEED_HIGH = 0,
  HPRT_SPEED_FULL = 1,
  HPRT_SPEED_LOW  = 2
};

enum {
  GINTSTS_CMODE_DEVICE = 0,
  GINTSTS_CMODE_HOST   = 1,
};

enum {
  HCTSIZ_PID_DATA0 = 0, // 00b
  HCTSIZ_PID_DATA2 = 1, // 01b
  HCTSIZ_PID_DATA1 = 2, // 10b
  HCTSIZ_PID_SETUP = 3, // 11b
};
enum {
  HCTSIZ_PID_MDATA = 3,
};

enum {
  GRXSTS_PKTSTS_GLOBAL_OUT_NAK      = 1,
  GRXSTS_PKTSTS_RX_DATA             = 2,
  GRXSTS_PKTSTS_RX_COMPLETE         = 3,
  GRXSTS_PKTSTS_SETUP_DONE          = 4,
  GRXSTS_PKTSTS_HOST_DATATOGGLE_ERR = 5,
  GRXSTS_PKTSTS_SETUP_RX            = 6,
  GRXSTS_PKTSTS_HOST_CHANNEL_HALTED = 7
};

// Same as TUSB_XFER_*
enum {
  HCCHAR_EPTYPE_CONTROL     = 0,
  HCCHAR_EPTYPE_ISOCHRONOUS = 1,
  HCCHAR_EPTYPE_BULK        = 2,
  HCCHAR_EPTYPE_INTERRUPT   = 3
};

enum {
  DCFG_SPEED_HIGH          = 0, // Highspeed with 30/60 Mhz
  DCFG_SPEED_FULL_30_60MHZ = 1, // Fullspeed with UTMI+/ULPI 30/60 Mhz
  DCFG_SPEED_LOW           = 2, // Lowspeed with FS PHY at 6 Mhz
  DCFG_SPEED_FULL_48MHZ    = 3, // Fullspeed with dedicated FS PHY at 48 Mhz
};

// Same as TUSB_XFER_*
enum {
  DEPCTL_EPTYPE_CONTROL     = 0,
  DEPCTL_EPTYPE_ISOCHRONOUS = 1,
  DEPCTL_EPTYPE_BULK        = 2,
  DEPCTL_EPTYPE_INTERRUPT   = 3
};

//--------------------------------------------------------------------
// Common Register Bitfield
//--------------------------------------------------------------------
typedef union {
  uint32_t value;
  struct TU_ATTR_PACKED {
    uint32_t ses_req_scs           : 1; //  0 Session request success
    uint32_t ses_req               : 1; //  1 Session request
    uint32_t vbval_ov_en           : 1; //  2 VBUS valid override enable
    uint32_t vbval_ov_val          : 1; //  3 VBUS valid override value
    uint32_t aval_ov_en            : 1; //  4 A-peripheral session valid override enable
    uint32_t aval_ov_al            : 1; //  5 A-peripheral session valid override value
    uint32_t bval_ov_en            : 1; //  6 B-peripheral session valid override enable
    uint32_t bval_ov_val           : 1; //  7 B-peripheral session valid override value
    uint32_t hng_scs               : 1; //  8 Host negotiation success
    uint32_t hnp_rq                : 1; //  9 HNP (host negotiation protocol) request
    uint32_t host_set_hnp_en       : 1; // 10 Host set HNP enable
    uint32_t dev_hnp_en            : 1; // 11 Device HNP enabled
    uint32_t embedded_host_en      : 1; // 12 Embedded host enable
    uint32_t rsv13_14              : 2; // 13.14 Reserved
    uint32_t dbnc_filter_bypass    : 1; // 15 Debounce filter bypass
    uint32_t cid_status            : 1; // 16 Connector ID status
    uint32_t dbnc_done             : 1; // 17 Debounce done
    uint32_t ases_valid            : 1; // 18 A-session valid
    uint32_t bses_valid            : 1; // 19 B-session valid
    uint32_t otg_ver               : 1; // 20 OTG version 0: v1.3, 1: v2.0
    uint32_t current_mode          : 1; // 21 Current mode of operation. Only from v3.00a
    uint32_t mult_val_id_bc        : 5; // 22..26 Multi-valued input pin ID battery charger
    uint32_t chirp_en              : 1; // 27 Chirp detection enable
    uint32_t rsv28_30              : 3; // 28.30: Reserved
    uint32_t test_mode_corr_eusb2  : 1; // 31 Test mode control for eUSB2 PHY
  };
} dwc2_gotgctl_t;
TU_VERIFY_STATIC(sizeof(dwc2_gotgctl_t) == 4, "incorrect size");

typedef union {
  uint32_t value;
  struct TU_ATTR_PACKED {
    uint32_t rsv0_1                : 2; //  0..1  Reserved
    uint32_t ses_end_det           : 1; //  2     Session end detected
    uint32_t rsv3_7                : 5; //  3..7  Reserved
    uint32_t srs_status_change     : 1; //  8     Session request success status change
    uint32_t hns_status_change     : 1; //  9     Host negotiation success status change
    uint32_t rsv10_16              : 7; // 10..16 Reserved
    uint32_t hng_det               : 1; // 17     Host negotiation detected
    uint32_t adev_timeout_change   : 1; // 18     A-device timeout change
    uint32_t dbnc_done             : 1; // 19     Debounce done
    uint32_t mult_val_lp_change    : 1; // 20     Multi-valued input pin change
    uint32_t rsv21_31              :11; // 21..31 Reserved
  };
} dwc2_gotgint_t;
TU_VERIFY_STATIC(sizeof(dwc2_gotgint_t) == 4, "incorrect size");

typedef union {
  uint32_t value;
  struct TU_ATTR_PACKED {
    uint32_t gintmask              :  1; //  0 Global interrupt mask
    uint32_t hbst_len              :  4; //  1..4 Burst length/type
    uint32_t dma_en                :  1; //  5 DMA enable
    uint32_t rsv6                  :  1; //  6 Reserved
    uint32_t nptxf_empty_lvl       :  1; //  7 Non-periodic Tx FIFO empty level
    uint32_t ptxf_empty_lvl        :  1; //  8 Periodic Tx FIFO empty level
    uint32_t rsv9_20               : 12; //  9.20: Reserved
    uint32_t remote_mem_support    :  1; // 21 Remote memory support
    uint32_t notify_all_dma_write  :  1; // 22 Notify all DMA writes
    uint32_t ahb_single            :  1; // 23 AHB single
    uint32_t inv_desc_endian       :  1; // 24 Inverse descriptor endian
    uint32_t rsv25_31              :  7; // 25..31 Reserved
  };
} dwc2_gahbcfg_t;
TU_VERIFY_STATIC(sizeof(dwc2_gahbcfg_t) == 4, "incorrect size");

typedef union {
  uint32_t value;
  struct TU_ATTR_PACKED {
    uint32_t timeout_cal             :  3; /* 0..2 Timeout calibration.
      The USB standard timeout value for high-speed operation is 736 to 816 (inclusive) bit times. The USB standard
      timeout value for full- speed operation is 16 to 18 (inclusive) bit times. The application must program this field
      based on the speed of enumeration. The number of bit times added per PHY clock are as follows:
      - High-speed: PHY clock One 30-MHz = 16 bit times, One 60-MHz = 8 bit times
      - Full-speed: PHY clock One 30-MHz = 0.4 bit times, One 60-MHz = 0.2 bit times, One 48-MHz = 0.25 bit times */
    uint32_t phy_if16                : 1; // 3 PHY interface. 0: 8 bits, 1: 16 bits
    uint32_t ulpi_utmi_sel           : 1; // 4 ULPI/UTMI select. 0: UTMI+, 1: ULPI
    uint32_t fs_intf_sel             : 1; // 5 Fullspeed serial interface select. 0: 6-pin, 1: 3-pin
    uint32_t phy_sel                 : 1; // 6 HS/FS PHY selection. 0: HS UTMI+ or ULPI, 1: FS serial transceiver
    uint32_t ddr_sel                 : 1; // 7 ULPI DDR select. 0: Single data rate 8-bit, 1: Double data rate 4-bit
    uint32_t srp_capable             : 1; // 8 SRP-capable
    uint32_t hnp_capable             : 1; // 9 HNP-capable
    uint32_t turnaround_time         : 4; // 10..13 Turnaround time. 9: 8-bit UTMI+, 5: 16-bit UTMI+
    uint32_t rsv14                   : 1; // 14 Reserved
    uint32_t phy_low_power_clk_sel   : 1; /* 15 PHY low-power clock select either 480-MHz or 48-MHz (low-power) PHY mode.
      In FS/LS modes, the PHY can usually operate on a 48-MHz clock to save power. This bit is valid only for UTMI+ PHYs.
      - 0: 480 Mhz internal PLL: the UTMI interface operates at either 60 MHz (8 bit) or 30 MHz (16-bit)
      - 1 48 Mhz external clock: the UTMI interface operates at 48 MHz in FS mode and at either 48 or 6 MHz in LS mode */
    uint32_t otg_i2c_sel             : 1; // 16 OTG I2C interface select. 0: UTMI-FS, 1: I2C for OTG signals
    uint32_t ulpi_fsls               : 1; /* 17 ULPI FS/LS select. 0: ULPI, 1: ULPI FS/LS.
                                              valid only when the FS serial transceiver is selected on the ULPI PHY. */
    uint32_t ulpi_auto_resume        : 1; // 18 ULPI Auto-resume
    uint32_t ulpi_clk_sus_m          : 1; // 19 ULPI Clock SuspendM
    uint32_t ulpi_ext_vbus_drv       : 1; // 20 ULPI External VBUS Drive
    uint32_t ulpi_int_vbus_indicator : 1; // 21 ULPI Internal VBUS Indicator
    uint32_t term_sel_dl_pulse       : 1; // 22 TermSel DLine pulsing
    uint32_t indicator_complement    : 1; // 23 Indicator complement
    uint32_t indicator_pass_through  : 1; // 24 Indicator pass through
    uint32_t ulpi_if_protect_disable : 1; // 25 ULPI interface protect disable
    uint32_t ic_usb_capable          : 1; // 26 IC_USB Capable
    uint32_t ic_usb_traf_ctl         : 1; // 27 IC_USB Traffic Control
    uint32_t tx_end_delay            : 1; // 28 TX end delay
    uint32_t force_host_mode         : 1; // 29 Force host mode
    uint32_t force_dev_mode          : 1; // 30 Force device mode
    uint32_t corrupt_tx_pkt          : 1; // 31 Corrupt Tx packet. 0: normal, 1: debug
  };
} dwc2_gusbcfg_t;
TU_VERIFY_STATIC(sizeof(dwc2_gusbcfg_t) == 4, "incorrect size");

typedef union {
  uint32_t value;
  struct TU_ATTR_PACKED {
    uint32_t core_soft_rst      : 1; // 0 Core Soft Reset
    uint32_t piufs_soft_rst     : 1; // 1 PIU FS Dedicated Controller Soft Reset
    uint32_t frame_counter_rst  : 1; // 2 Frame Counter Reset (host)
    uint32_t intoken_q_flush    : 1; // 3 IN Token Queue Flush
    uint32_t rx_fifo_flush      : 1; // 4 RX FIFO Flush
    uint32_t tx_fifo_flush      : 1; // 5 TX FIFO Flush
    uint32_t tx_fifo_num        : 5; // 6..10 TX FIFO Number
    uint32_t rsv11_28           :18; // 11..28 Reserved
    uint32_t core_soft_rst_done : 1; // 29 Core Soft Reset Done, from v4.20a
    uint32_t dma_req            : 1; // 30 DMA Request
    uint32_t ahb_idle           : 1; // 31 AHB Idle
  };
} dwc2_grstctl_t;
TU_VERIFY_STATIC(sizeof(dwc2_grstctl_t) == 4, "incorrect size");

typedef union {
  uint32_t value;
  struct TU_ATTR_PACKED {
    uint32_t ep_ch_num     : 4; // 0..3 Endpoint/Channel Number
    uint32_t byte_count    :11; // 4..14 Byte Count
    uint32_t dpid          : 2; // 15..16 Data PID
    uint32_t packet_status : 4; // 17..20 Packet Status
    uint32_t frame_number  : 4; // 21..24 Frame Number
    uint32_t rsv25_31      : 7; // 25..31 Reserved
  };
} dwc2_grxstsp_t;
TU_VERIFY_STATIC(sizeof(dwc2_grxstsp_t) == 4, "incorrect size");

typedef union {
  uint32_t value;
  struct TU_ATTR_PACKED {
    uint32_t op_mode                : 3; // 0..2 HNP/SRP Host/Device/OTG mode
    uint32_t arch                   : 2; // 3..4 Slave/External/Internal DMA
    uint32_t single_point           : 1; // 5 0: support hub and split | 1: no hub, no split
    uint32_t hs_phy_type            : 2; // 6..7 0: not supported | 1: UTMI+ | 2: ULPI | 3: UTMI+ and ULPI
    uint32_t fs_phy_type            : 2; // 8..9 0: not supported | 1: dedicated | 2: UTMI+ | 3: ULPI
    uint32_t num_dev_ep             : 4; // 10..13 Number of device endpoints (excluding EP0)
    uint32_t num_host_ch            : 4; // 14..17 Number of host channel (excluding control)
    uint32_t period_channel_support : 1; // 18 Support Periodic OUT Host Channel
    uint32_t enable_dynamic_fifo    : 1; // 19 Dynamic FIFO Sizing Enabled
    uint32_t mul_proc_intrpt        : 1; // 20 Multi-Processor Interrupt enabled (OTG_MULTI_PROC_INTRPT)
    uint32_t reserved21             : 1; // 21 reserved
    uint32_t nptx_q_depth           : 2; // 22..23 Non-periodic request queue depth: 0 = 2.  1 = 4, 2 = 8
    uint32_t ptx_q_depth            : 2; // 24..25 Host periodic request queue depth: 0 = 2.  1 = 4, 2 = 8
    uint32_t token_q_depth          : 5; // 26..30 Device IN token sequence learning queue depth: 0-30
    uint32_t otg_enable_ic_usb      : 1; // 31 IC_USB mode specified for mode of operation
  };
} dwc2_ghwcfg2_t;
TU_VERIFY_STATIC(sizeof(dwc2_ghwcfg2_t) == 4, "incorrect size");

typedef union {
  uint32_t value;
  struct TU_ATTR_PACKED {
    uint32_t xfer_size_width          : 4;  // 0..3 Transfer size counter in bits = 11 + n (max 19 bits)
    uint32_t packet_size_width        : 3;  // 4..6 Packet size counter in bits = 4 + n (max 10 bits)
    uint32_t otg_enable               : 1;  // 7 OTG capable
    uint32_t i2c_enable               : 1;  // 8 I2C interface is available
    uint32_t vendor_ctrl_itf          : 1;  // 9 Vendor control interface is available
    uint32_t optional_feature_removed : 1;  // 10 remove User ID, GPIO, SOF toggle & counter to save gate count
    uint32_t synch_reset              : 1;  // 11 0: async reset | 1: synch reset
    uint32_t otg_adp_support          : 1;  // 12 ADP logic is present along with HSOTG controller
    uint32_t otg_enable_hsic          : 1;  // 13 1: HSIC-capable with shared UTMI PHY interface | 0: non-HSIC
    uint32_t battery_charger_support  : 1;  // s14 upport battery charger
    uint32_t lpm_mode                 : 1;  // 15 LPM mode
    uint32_t dfifo_depth              : 16; // DFIFO depth - EP_LOC_CNT in terms of 32-bit words
  };
} dwc2_ghwcfg3_t;
TU_VERIFY_STATIC(sizeof(dwc2_ghwcfg3_t) == 4, "incorrect size");

typedef union {
  uint32_t value;
  struct TU_ATTR_PACKED {
    uint32_t num_dev_period_in_ep  : 4; // 0..3 Number of Device Periodic IN Endpoints
    uint32_t partial_powerdown     : 1; // 4 Partial Power Down Enabled
    uint32_t ahb_freq_min          : 1; // 5 1: minimum of AHB frequency is less than 60 MHz
    uint32_t hibernation           : 1; // 6 Hibernation feature is enabled
    uint32_t extended_hibernation  : 1; // 7 Extended Hibernation feature is enabled
    uint32_t reserved8             : 1; // 8 Reserved
    uint32_t enhanced_lpm_support1 : 1; // 9 Enhanced LPM Support1
    uint32_t service_interval_flow : 1; // 10 Service Interval flow is supported
    uint32_t ipg_isoc_support      : 1; // 11 Interpacket GAP ISO OUT worst-case is supported
    uint32_t acg_support           : 1; // 12 Active clock gating is supported
    uint32_t enhanced_lpm_support  : 1; // 13 Enhanced LPM Support
    uint32_t phy_data_width        : 2; // 14..15 0: 8 bits | 1: 16 bits | 2: 8/16 software selectable
    uint32_t ctrl_ep_num           : 4; // 16..19 Number of Device control endpoints in addition to EP0
    uint32_t iddg_filter           : 1; // 20 IDDG Filter Enabled
    uint32_t vbus_valid_filter     : 1; // 21 VBUS Valid Filter Enabled
    uint32_t a_valid_filter        : 1; // 22 A Valid Filter Enabled
    uint32_t b_valid_filter        : 1; // 23 B Valid Filter Enabled
    uint32_t session_end_filter    : 1; // 24 Session End Filter Enabled
    uint32_t dedicated_fifos       : 1; // 25 Dedicated tx fifo for device IN Endpoint
    uint32_t num_dev_in_eps        : 4; // 26..29 Number of device IN endpoints (excluding EP0)
    uint32_t dma_desc_enabled      : 1; // scatter/gather DMA configuration enabled
    uint32_t dma_desc_dynamic      : 1; // Dynamic scatter/gather DMA
  };
} dwc2_ghwcfg4_t;
TU_VERIFY_STATIC(sizeof(dwc2_ghwcfg4_t) == 4, "incorrect size");

typedef union {
  uint32_t value;
  struct TU_ATTR_PACKED {
    uint32_t fifo_available      : 16; // 0..15 Number of words available in the Tx FIFO
    uint32_t req_queue_available :  8; // 16..23 Number of spaces available in the NPT transmit request queue for both IN and OU
                                       // 24..31 is top entry in the request queue that is currently being processed by the MAC
    uint32_t qtop_terminate      :  1; // 24 Last entry for selected channel
    uint32_t qtop_type           :  2; // 25..26 Token (0) In/Out (1) ZLP, (2) Ping/cspit, (3) Channel halt command
    uint32_t qtop_ch_num         :  4; // 27..30 Channel number
  };
} dwc2_hnptxsts_t;
TU_VERIFY_STATIC(sizeof(dwc2_hnptxsts_t) == 4, "incorrect size");

typedef union {
  uint32_t value;
  struct TU_ATTR_PACKED {
    uint32_t fifo_available      :16; // 0..15 Number of words available in the Tx FIFO
    uint32_t req_queue_available : 7; // 16..22 Number of spaces available in the PTX transmit request queue
    uint32_t qtop_terminate      : 1; // 23 Last entry for selected channel
    uint32_t qtop_last_period    : 1; // 24 Last entry for selected channel is a periodic entry
    uint32_t qtop_type           : 2; // 25..26 Token (0) In/Out (1) ZLP, (2) Ping/cspit, (3) Channel halt command
    uint32_t qtop_ch_num         : 4; // 27..30 Channel number
    uint32_t qtop_odd_frame      : 1; // 31 Send in odd frame
  };
} dwc2_hptxsts_t;
TU_VERIFY_STATIC(sizeof(dwc2_hptxsts_t) == 4, "incorrect size");

typedef union {
  uint32_t value;
  struct TU_ATTR_PACKED {
    uint32_t conn_status         : 1; // 0 Port connect status
    uint32_t conn_detected       : 1; // 1 Port connect detected
    uint32_t enable              : 1; // 2 Port enable status
    uint32_t enable_change       : 1; // 3 Port enable change
    uint32_t over_current_active : 1; // 4 Port Over-current active
    uint32_t over_current_change : 1; // 5 Port Over-current change
    uint32_t resume              : 1; // 6 Port resume
    uint32_t suspend             : 1; // 7 Port suspend
    uint32_t reset               : 1; // 8 Port reset
    uint32_t rsv9                : 1; // 9 Reserved
    uint32_t line_status         : 2; // 10..11 Line status
    uint32_t power               : 1; // 12 Port power
    uint32_t test_control        : 4; // 13..16 Port Test control
    uint32_t speed               : 2; // 17..18 Port speed
    uint32_t rsv19_31            :13; // 19..31 Reserved
  };
} dwc2_hprt_t;
TU_VERIFY_STATIC(sizeof(dwc2_hprt_t) == 4, "incorrect size");

typedef union {
  uint32_t value;
  struct TU_ATTR_PACKED {
    uint32_t ep_size         : 11; // 0..10 Maximum packet size
    uint32_t ep_num          :  4; // 11..14 Endpoint number
    uint32_t ep_dir          :  1; // 15 Endpoint direction
    uint32_t rsv16           :  1; // 16 Reserved
    uint32_t low_speed_dev   :  1; // 17 Low-speed device
    uint32_t ep_type         :  2; // 18..19 Endpoint type
    uint32_t err_multi_count :  2; // 20..21 Error (splitEn = 1) / Multi (SplitEn = 0)  count
    uint32_t dev_addr        :  7; // 22..28 Device address
    uint32_t odd_frame       :  1; // 29 Odd frame
    uint32_t disable         :  1; // 30 Channel disable
    uint32_t enable          :  1; // 31 Channel enable
  };
} dwc2_channel_char_t;
TU_VERIFY_STATIC(sizeof(dwc2_channel_char_t) == 4, "incorrect size");

typedef union {
  uint32_t value;
  struct TU_ATTR_PACKED {
    uint32_t hub_port    :  7; // 0..6 Hub port number
    uint32_t hub_addr    :  7; // 7..13 Hub address
    uint32_t xact_pos    :  2; // 14..15 Transaction position
    uint32_t split_compl :  1; // 16 Split completion
    uint32_t rsv17_30    : 14; // 17..30 Reserved
    uint32_t split_en    :  1; // 31 Split enable
  };
} dwc2_channel_split_t;
TU_VERIFY_STATIC(sizeof(dwc2_channel_split_t) == 4, "incorrect size");

typedef union {
  uint32_t value;
  struct TU_ATTR_PACKED {
    uint32_t xfer_size    : 19; // 0..18 Transfer size in bytes
    uint32_t packet_count : 10; // 19..28 Number of packets
    uint32_t pid          :  2; // 29..30 Packet ID
    uint32_t do_ping      :  1; // 31 Do PING
  };
} dwc2_channel_tsize_t;
TU_VERIFY_STATIC(sizeof(dwc2_channel_tsize_t) == 4, "incorrect size");

typedef union {
  uint32_t value;
  struct TU_ATTR_PACKED {
    uint32_t num        : 16; // 0..15 Frame number
    uint32_t remainning : 16; // 16..31 Frame remaining
  };
} dwc2_hfnum_t;
TU_VERIFY_STATIC(sizeof(dwc2_hfnum_t) == 4, "incorrect size");

// Host Channel
typedef struct {
  volatile uint32_t hcchar;       // 500 + 20*ch Host Channel Characteristics
  volatile uint32_t hcsplt;       // 504 + 20*ch Host Channel Split Control
  volatile uint32_t hcint;        // 508 + 20*ch Host Channel Interrupt
  volatile uint32_t hcintmsk;     // 50C + 20*ch Host Channel Interrupt Mask
  volatile uint32_t hctsiz;       // 510 + 20*ch Host Channel Transfer Size
  volatile uint32_t hcdma;        // 514 + 20*ch Host Channel DMA Address
            uint32_t reserved518; // 518 + 20*ch
  volatile uint32_t hcdmab;       // 51C + 20*ch Host Channel DMA Address
} dwc2_channel_t;

//--------------------------------------------------------------------
// Device Register Bitfield
//--------------------------------------------------------------------
typedef union {
  uint32_t value;
  struct TU_ATTR_PACKED {
    uint32_t speed                    : 2; // 0..1 Speed
    uint32_t nzsts_out_handshake      : 1; // 2 Non-zero-length status OUT handshake
    uint32_t en_32khz_suspsend        : 1; // 3 Enable 32-kHz SUSPEND mode
    uint32_t address                  : 7; // 4..10 Device address
    uint32_t period_frame_interval    : 2; // 11..12 Periodic frame interval
    uint32_t en_out_nak               : 1; // 13 Enable Device OUT NAK
    uint32_t xcvr_delay               : 1; // 14 Transceiver delay
    uint32_t erratic_int_mask         : 1; // 15 Erratic interrupt mask
    uint32_t rsv16                    : 1; // 16 Reserved
    uint32_t ipg_iso_support          : 1; // 17 Interpacket gap ISO support
    uint32_t epin_mismatch_count      : 5; // 18..22 EP IN mismatch count
    uint32_t dma_desc                 : 1; // 23 Enable scatter/gather DMA descriptor
    uint32_t period_schedule_interval : 2; // 24..25 Periodic schedule interval for scatter/gather DMA
    uint32_t resume_valid             : 6; // 26..31 Resume valid period
  };
} dwc2_dcfg_t;
TU_VERIFY_STATIC(sizeof(dwc2_dcfg_t) == 4, "incorrect size");

typedef union {
  uint32_t value;
  struct TU_ATTR_PACKED {
    uint32_t remote_wakeup_signal   : 1; // 0 Remote wakeup signal
    uint32_t soft_disconnet         : 1; // 1 Soft disconnect
    uint32_t gnp_in_nak_status      : 1; // 2 Global non-periodic NAK IN status
    uint32_t gout_nak_status        : 1; // 3 Global OUT NAK status
    uint32_t test_control           : 3; // 4..6 Test control
    uint32_t set_gnp_in_nak         : 1; // 7 Set global non-periodic IN NAK
    uint32_t clear_gnp_in_nak       : 1; // 8 Clear global non-periodic IN NAK
    uint32_t set_gout_nak           : 1; // 9 Set global OUT NAK
    uint32_t clear_gout_nak         : 1; // 10 Clear global OUT NAK
    uint32_t poweron_prog_done      : 1; // 11 Power-on programming done
    uint32_t rsv12                  : 1; // 12 Reserved
    uint32_t global_multi_count     : 2; // 13..14 Global multi-count
    uint32_t ignore_frame_number    : 1; // 15 Ignore frame number
    uint32_t nak_on_babble          : 1; // 16 NAK on babble
    uint32_t en_cont_on_bna         : 1; // 17 Enable continue on BNA
    uint32_t deep_sleep_besl_reject : 1; // 18 Deep sleep BESL reject
    uint32_t service_interval       : 1; // 19 Service interval for ISO IN endpoint
    uint32_t rsv20_31               :12; // 20..31 Reserved
  };
} dwc2_dctl_t;
TU_VERIFY_STATIC(sizeof(dwc2_dctl_t) == 4, "incorrect size");

typedef union {
  uint32_t value;
  struct TU_ATTR_PACKED {
    uint32_t suspend_status : 1; // 0 Suspend status
    uint32_t enum_speed     : 2; // 1..2 Enumerated speed
    uint32_t erratic_err    : 1; // 3 Erratic error
    uint32_t rsv4_7         : 4; // 4..7 Reserved
    uint32_t frame_number   :14; // 8..21 Frame/MicroFrame number
    uint32_t line_status    : 2; // 22..23 Line status
    uint32_t rsv24_31       : 8; // 24..31 Reserved
  };
} dwc2_dsts_t;
TU_VERIFY_STATIC(sizeof(dwc2_dsts_t) == 4, "incorrect size");

typedef union {
  uint32_t value;
  struct TU_ATTR_PACKED {
    uint32_t xfer_complete       : 1; // 0 Transfer complete
    uint32_t disabled            : 1; // 1 Endpoint disabled
    uint32_t ahb_err             : 1; // 2 AHB error
    uint32_t timeout             : 1; // 3 Timeout
    uint32_t in_rx_txfe          : 1; // 4 IN token received when TxFIFO is empty
    uint32_t in_rx_ep_mismatch   : 1; // 5 IN token received with EP mismatch
    uint32_t in_ep_nak_effective : 1; // 6 IN endpoint NAK effective
    uint32_t txfifo_empty        : 1; // 7 TX FIFO empty
    uint32_t txfifo_underrun     : 1; // 8 Tx FIFO under run
    uint32_t bna                 : 1; // 9 Buffer not available
    uint32_t rsv10               : 1; // 10 Reserved
    uint32_t iso_packet_drop     : 1; // 11 Isochronous OUT packet drop status
    uint32_t babble_err          : 1; // 12 Babble error
    uint32_t nak                 : 1; // 13 NAK
    uint32_t nyet                : 1; // 14 NYET
    uint32_t rsv14_31            :17; // 15..31 Reserved
  };
} dwc2_diepint_t;
TU_VERIFY_STATIC(sizeof(dwc2_diepint_t) == 4, "incorrect size");

typedef union {
  uint32_t value;
  struct TU_ATTR_PACKED {
    uint32_t mps                : 11; // 0..10 Maximum packet size, EP0 only use 2 bits
    uint32_t next_ep            : 4;  // 11..14 Next endpoint number
    uint32_t active             : 1;  // 15 Active
    uint32_t dpid_iso_odd       : 1;  // 16 DATA0/DATA1 for bulk/interrupt, odd frame for isochronous
    uint32_t nak_status         : 1;  // 17 NAK status
    uint32_t type               : 2;  // 18..19 Endpoint type
    uint32_t rsv20              : 1;  // 20 Reserved
    uint32_t stall              : 1;  // 21 Stall
    uint32_t tx_fifo_num        : 4;  // 22..25 Tx FIFO number (IN)
    uint32_t clear_nak          : 1;  // 26 Clear NAK
    uint32_t set_nak            : 1;  // 27 Set NAK
    uint32_t set_data0_iso_even : 1;  // 28 Set DATA0 if bulk/interrupt, even frame for isochronous
    uint32_t set_data1_iso_odd  : 1;  // 29 Set DATA1 if bulk/interrupt, odd frame for isochronous
    uint32_t disable            : 1;  // 30 Disable
    uint32_t enable             : 1;  // 31 Enable
  };
} dwc2_depctl_t;
TU_VERIFY_STATIC(sizeof(dwc2_depctl_t) == 4, "incorrect size");

typedef union {
  uint32_t value;
  struct TU_ATTR_PACKED {
    uint32_t xfer_complete      : 1; // 0 Transfer complete
    uint32_t disabled           : 1; // 1 Endpoint disabled
    uint32_t ahb_err            : 1; // 2 AHB error
    uint32_t setup_phase_done   : 1; // 3 Setup phase done
    uint32_t out_rx_ep_disabled : 1; // 4 OUT token received when endpoint disabled
    uint32_t status_phase_rx    : 1; // 5 Status phase received
    uint32_t setup_b2b          : 1; // 6 Setup packet back-to-back
    uint32_t rsv7               : 1; // 7 Reserved
    uint32_t out_packet_err     : 1; // 8 OUT packet error
    uint32_t bna                : 1; // 9 Buffer not available
    uint32_t rsv10              : 1; // 10 Reserved
    uint32_t iso_packet_drop    : 1; // 11 Isochronous OUT packet drop status
    uint32_t babble_err         : 1; // 12 Babble error
    uint32_t nak                : 1; // 13 NAK
    uint32_t nyet               : 1; // 14 NYET
    uint32_t setup_packet_rx    : 1; // 15 Setup packet received (Buffer DMA Mode only)
    uint32_t rsv16_31           :16; // 16..31 Reserved
  };
} dwc2_doepint_t;
TU_VERIFY_STATIC(sizeof(dwc2_doepint_t) == 4, "incorrect size");

typedef union {
  uint32_t value;
  struct TU_ATTR_PACKED {
    uint32_t xfer_size    : 19; // 0..18 Transfer size in bytes
    uint32_t packet_count : 10; // 19..28 Number of packets
    uint32_t mc_pid       :  2; // 29..30 IN: Multi Count, OUT: PID
  };
} dwc2_ep_tsize_t;
TU_VERIFY_STATIC(sizeof(dwc2_ep_tsize_t) == 4, "incorrect size");

// Device IN/OUT Endpoint
typedef struct {
  union {
    volatile uint32_t diepctl;
    volatile uint32_t doepctl;
    volatile uint32_t ctl;
  };
  uint32_t rsv04;
  union {
    volatile uint32_t intr;
    volatile uint32_t diepint;
    volatile uint32_t doepint;
  };
  uint32_t rsv0c;
  union {
    volatile uint32_t dieptsiz;
    volatile uint32_t doeptsiz;
    volatile uint32_t tsiz;
  };
  union {
    volatile uint32_t diepdma;
    volatile uint32_t doepdma;
  };
  volatile uint32_t dtxfsts;
  uint32_t rsv1c;
} dwc2_dep_t;

TU_VERIFY_STATIC(sizeof(dwc2_dep_t) == 0x20, "incorrect size");

//--------------------------------------------------------------------
// CSR Register Map
//--------------------------------------------------------------------
typedef struct {
  //------------- Core Global -------------
  volatile uint32_t gotgctl;            // 000 OTG Control and Status
  volatile uint32_t gotgint;            // 004 OTG Interrupt
  volatile uint32_t gahbcfg;            // 008 AHB Configuration
  volatile uint32_t gusbcfg;            // 00c USB Configuration
  volatile uint32_t grstctl;            // 010 Reset
  volatile uint32_t gintsts;            // 014 Interrupt
  volatile uint32_t gintmsk;            // 018 Interrupt Mask
  volatile uint32_t grxstsr;            // 01c Receive Status Debug Read
  volatile uint32_t grxstsp;            // 020 Receive Status Read/Pop
  volatile uint32_t grxfsiz;            // 024 Receive FIFO Size
  union {
    volatile uint32_t dieptxf0;         // 028 EP0 Tx FIFO Size
    volatile uint32_t gnptxfsiz;        // 028 Non-periodic Transmit FIFO Size
  };
  union {
    volatile uint32_t hnptxsts;         // 02c Non-periodic Transmit FIFO/Queue Status
    volatile uint32_t gnptxsts;
  };
  volatile uint32_t gi2cctl;            // 030 I2C Address
  volatile uint32_t gpvndctl;           // 034 PHY Vendor Control
  union {
    volatile uint32_t ggpio;            // 038 General Purpose IO
    volatile uint32_t stm32_gccfg;      // 038 STM32 General Core Configuration
  };
  volatile uint32_t guid;               // 03C User (Application programmable) ID
  volatile uint32_t gsnpsid;            // 040 Synopsys ID + Release version
  volatile uint32_t ghwcfg1;            // 044 User Hardware Configuration1: endpoint dir (2 bit per ep)
  volatile uint32_t ghwcfg2;            // 048 User Hardware Configuration2
  volatile uint32_t ghwcfg3;            // 04C User Hardware Configuration3
  union {
    volatile uint32_t ghwcfg4;          // 050 User Hardware Configuration4
    volatile dwc2_ghwcfg4_t ghwcfg4_bm;
  };
  volatile uint32_t glpmcfg;            // 054 Core LPM Configuration
  volatile uint32_t gpwrdn;             // 058 Power Down
  volatile uint32_t gdfifocfg;          // 05C DFIFO Software Configuration
  volatile uint32_t gadpctl;            // 060 ADP Timer, Control and Status
            uint32_t reserved64[39];    // 064..0FF
  volatile uint32_t hptxfsiz;           // 100 Host Periodic Tx FIFO Size
  volatile uint32_t dieptxf[15];        // 104..13C Device Periodic Transmit FIFO Size
            uint32_t reserved140[176];  // 140..3FF

  //------------ Host -------------
  volatile uint32_t hcfg;               // 400 Host Configuration
  volatile uint32_t hfir;               // 404 Host Frame Interval
  volatile uint32_t hfnum;              // 408 Host Frame Number / Frame Remaining
            uint32_t reserved40c;       // 40C
  volatile uint32_t hptxsts;            // 410 Host Periodic TX FIFO / Queue Status
  volatile uint32_t haint;              // 414 Host All Channels Interrupt
  volatile uint32_t haintmsk;           // 418 Host All Channels Interrupt Mask
  volatile uint32_t hflbaddr;           // 41C Host Frame List Base Address
            uint32_t reserved420[8];    // 420..43F
  volatile uint32_t hprt;               // 440 Host Port Control and Status
            uint32_t reserved444[47];   // 444..4FF

  //------------- Host Channel --------
  dwc2_channel_t    channel[16];        // 500..6FF Host Channels 0-15
            uint32_t reserved700[64];   // 700..7FF

  //------------- Device -----------
  volatile uint32_t dcfg;               // 800 Device Configuration
  volatile uint32_t dctl;               // 804 Device Control
  volatile uint32_t dsts;               // 808 Device Status (RO)
            uint32_t reserved80c;       // 80C
  volatile uint32_t diepmsk;            // 810 Device IN Endpoint Interrupt Mask
  volatile uint32_t doepmsk;            // 814 Device OUT Endpoint Interrupt Mask
  volatile uint32_t daint;              // 818 Device All Endpoints Interrupt
  volatile uint32_t daintmsk;           // 81C Device All Endpoints Interrupt Mask
  volatile uint32_t dtknqr1;            // 820 Device IN token sequence learning queue read1
  volatile uint32_t dtknqr2;            // 824 Device IN token sequence learning queue read2
  volatile uint32_t dvbusdis;           // 828 Device VBUS Discharge Time
  volatile uint32_t dvbuspulse;         // 82C Device VBUS Pulsing Time
  volatile uint32_t dthrctl;            // 830 Device threshold Control
  volatile uint32_t diepempmsk;         // 834 Device IN Endpoint FIFO Empty Interrupt Mask

  // Device Each Endpoint (IN/OUT) Interrupt/Mask for generating dedicated EP interrupt line require
  // OTG_MULTI_PROC_INTRPT=1
  volatile uint32_t deachint;           // 838 Device Each Endpoint Interrupt
  volatile uint32_t deachmsk;           // 83C Device Each Endpoint Interrupt mask
  volatile uint32_t diepeachmsk[16];    // 840..87C Device Each IN Endpoint mask
  volatile uint32_t doepeachmsk[16];    // 880..8BF Device Each OUT Endpoint mask
            uint32_t reserved8c0[16];   // 8C0..8FF

  //------------- Device Endpoint -----
  union {
    dwc2_dep_t ep[2][16];               // 0: IN, 1 OUT
    struct {
      dwc2_dep_t  epin[16];             // 900..AFF  IN Endpoints
      dwc2_dep_t epout[16];             // B00..CFF  OUT Endpoints
    };
  };
  uint32_t reservedd00[64];             // D00..DFF

  //------------- Power Clock ---------
  volatile uint32_t pcgcctl;            // E00 Power and Clock Gating Characteristic Control
  volatile uint32_t pcgcctl1;           // E04 Power and Clock Gating Characteristic Control 1
            uint32_t reservede08[126];  // E08..FFF

  //------------- FIFOs -------------
  // Word-accessed only using first pointer since it auto shift
  volatile uint32_t fifo[16][0x400];    // 1000..FFFF Endpoint FIFO
} dwc2_regs_t;

TU_VERIFY_STATIC(offsetof(dwc2_regs_t, hcfg   ) == 0x0400, "incorrect size");
TU_VERIFY_STATIC(offsetof(dwc2_regs_t, channel) == 0x0500, "incorrect size");
TU_VERIFY_STATIC(offsetof(dwc2_regs_t, dcfg   ) == 0x0800, "incorrect size");
TU_VERIFY_STATIC(offsetof(dwc2_regs_t, epin   ) == 0x0900, "incorrect size");
TU_VERIFY_STATIC(offsetof(dwc2_regs_t, epout  ) == 0x0B00, "incorrect size");
TU_VERIFY_STATIC(offsetof(dwc2_regs_t, pcgcctl) == 0x0E00, "incorrect size");
TU_VERIFY_STATIC(offsetof(dwc2_regs_t, fifo   ) == 0x1000, "incorrect size");

//--------------------------------------------------------------------+
// Register Bit Definitions
//--------------------------------------------------------------------+

/********************  Bit definition for GOTGCTL register  ********************/
#define GOTGCTL_AVALOEN_Pos              (4U)
#define GOTGCTL_AVALOEN_Msk              (0x1UL << GOTGCTL_AVALOEN_Pos)           // 0x00000010
#define GOTGCTL_AVALOEN                  GOTGCTL_AVALOEN_Msk                      // A-peripheral session valid override enable
#define GOTGCTL_BVALOEN_Pos              (6U)
#define GOTGCTL_BVALOEN_Msk              (0x1UL << GOTGCTL_BVALOEN_Pos)           // 0x00000040
#define GOTGCTL_BVALOEN                  GOTGCTL_BVALOEN_Msk                      // B-peripheral session valid override enable
#define GOTGCTL_BVALOVAL_Pos             (7U)
#define GOTGCTL_BVALOVAL_Msk             (0x1UL << GOTGCTL_BVALOVAL_Pos)          // 0x00000080
#define GOTGCTL_BVALOVAL                 GOTGCTL_BVALOVAL_Msk                     // B-peripheral session valid override value

/********************  Bit definition for HCFG register  ********************/

/********************  Bit definition for PCGCR register  ********************/

/********************  Bit definition for GOTGINT register  ********************/
#define GOTGINT_SEDET_Pos                (2U)
#define GOTGINT_SEDET_Msk                (0x1UL << GOTGINT_SEDET_Pos)             // 0x00000004
#define GOTGINT_SEDET                    GOTGINT_SEDET_Msk                        // Session end detected

/********************  Bit definition for DCFG register  ********************/
#define DCFG_DSPD_Pos                    (0U)
#define DCFG_DSPD_Msk                    (0x3UL << DCFG_DSPD_Pos)                 // 0x00000003
#define DCFG_DSPD_FS_HSPHY               1    // Fullspeed on HS PHY
#define DCFG_DSPD_FS                     3    // Fullspeed on FS PHY

#define DCFG_NZLSOHSK_Pos                (2U)
#define DCFG_NZLSOHSK_Msk                (0x1UL << DCFG_NZLSOHSK_Pos)             // 0x00000004
#define DCFG_NZLSOHSK                    DCFG_NZLSOHSK_Msk                        // Nonzero-length status OUT handshake

#define DCFG_DAD_Pos                     (4U)
#define DCFG_DAD_Msk                     (0x7FUL << DCFG_DAD_Pos)                 // 0x000007F0

#define DCFG_XCVRDLY_Pos                 (14U)
#define DCFG_XCVRDLY_Msk                 (0x1UL << DCFG_XCVRDLY_Pos)             // 0x00004000
#define DCFG_XCVRDLY                     DCFG_XCVRDLY_Msk                        // Enables delay between xcvr_sel and txvalid during device chirp

/********************  Bit definition for DCTL register  ********************/
#define DCTL_RWUSIG_Pos                  (0U)
#define DCTL_RWUSIG_Msk                  (0x1UL << DCTL_RWUSIG_Pos)               // 0x00000001
#define DCTL_RWUSIG                      DCTL_RWUSIG_Msk                          // Remote wakeup signaling
#define DCTL_SDIS_Pos                    (1U)
#define DCTL_SDIS_Msk                    (0x1UL << DCTL_SDIS_Pos)                 // 0x00000002
#define DCTL_SDIS                        DCTL_SDIS_Msk                            // Soft disconnect
#define DCTL_SGONAK_Pos                  (9U)
#define DCTL_SGONAK_Msk                  (0x1UL << DCTL_SGONAK_Pos)               // 0x00000200
#define DCTL_SGONAK                      DCTL_SGONAK_Msk                          // Set global OUT NAK
#define DCTL_CGONAK_Pos                  (10U)
#define DCTL_CGONAK_Msk                  (0x1UL << DCTL_CGONAK_Pos)               // 0x00000400
#define DCTL_CGONAK                      DCTL_CGONAK_Msk                          // Clear global OUT NAK

/********************  Bit definition for HFIR register  ********************/

/********************  Bit definition for HFNUM register  ********************/

/********************  Bit definition for DSTS register  ********************/
#define DSTS_SUSPSTS_Pos                 (0U)
#define DSTS_SUSPSTS_Msk                 (0x1UL << DSTS_SUSPSTS_Pos)              // 0x00000001
#define DSTS_SUSPSTS                     DSTS_SUSPSTS_Msk                         // Suspend status
#define DSTS_FNSOF_Pos                   (8U)
#define DSTS_FNSOF_Msk                   (0x3FFFUL << DSTS_FNSOF_Pos)             // 0x003FFF00
#define DSTS_FNSOF                       DSTS_FNSOF_Msk                           // Frame number of the received SOF

/********************  Bit definition for GAHBCFG register  ********************/
#define GAHBCFG_GINT_Pos                 (0U)
#define GAHBCFG_GINT_Msk                 (0x1UL << GAHBCFG_GINT_Pos)              // 0x00000001
#define GAHBCFG_GINT                     GAHBCFG_GINT_Msk                         // Global interrupt mask
#define GAHBCFG_HBSTLEN_Pos              (1U)
#define GAHBCFG_HBSTLEN_2                (0x3UL << GAHBCFG_HBSTLEN_Pos)           // INCR4
#define GAHBCFG_DMAEN_Pos                (5U)
#define GAHBCFG_DMAEN_Msk                (0x1UL << GAHBCFG_DMAEN_Pos)             // 0x00000020
#define GAHBCFG_DMAEN                    GAHBCFG_DMAEN_Msk                        // DMA enable

/********************  Bit definition for GUSBCFG register  ********************/
#define GUSBCFG_TOCAL_Pos                (0U)
#define GUSBCFG_PHYIF16_Pos              (3U)
#define GUSBCFG_PHYIF16_Msk              (0x1UL << GUSBCFG_PHYIF16_Pos)           // 0x00000008
#define GUSBCFG_PHYIF16                  GUSBCFG_PHYIF16_Msk                      // PHY Interface (PHYIf)
#define GUSBCFG_ULPI_UTMI_SEL_Pos        (4U)
#define GUSBCFG_ULPI_UTMI_SEL_Msk        (0x1UL << GUSBCFG_ULPI_UTMI_SEL_Pos)     // 0x00000010
#define GUSBCFG_ULPI_UTMI_SEL            GUSBCFG_ULPI_UTMI_SEL_Msk                // ULPI or UTMI+ Select (ULPI_UTMI_Sel)
#define GUSBCFG_PHYSEL_Pos               (6U)
#define GUSBCFG_PHYSEL_Msk               (0x1UL << GUSBCFG_PHYSEL_Pos)            // 0x00000040
#define GUSBCFG_PHYSEL                   GUSBCFG_PHYSEL_Msk                       // USB 2.0 high-speed ULPI PHY or USB 1.1 full-speed serial transceiver select
#define GUSBCFG_DDRSEL                   TU_BIT(7)                                // Single Data Rate (SDR) or Double Data Rate (DDR) or ULPI interface.
#define GUSBCFG_TRDT_Pos                 (10U)
#define GUSBCFG_TRDT_Msk                 (0xFUL << GUSBCFG_TRDT_Pos)              // 0x00003C00
#define GUSBCFG_ULPIFSLS_Pos             (17U)
#define GUSBCFG_ULPIFSLS_Msk             (0x1UL << GUSBCFG_ULPIFSLS_Pos)          // 0x00020000
#define GUSBCFG_ULPIFSLS                 GUSBCFG_ULPIFSLS_Msk                     // ULPI FS/LS select
#define GUSBCFG_ULPICSM_Pos              (19U)
#define GUSBCFG_ULPICSM_Msk              (0x1UL << GUSBCFG_ULPICSM_Pos)           // 0x00080000
#define GUSBCFG_ULPICSM                  GUSBCFG_ULPICSM_Msk                      // ULPI Clock SuspendM
#define GUSBCFG_ULPIEVBUSD_Pos           (20U)
#define GUSBCFG_ULPIEVBUSD_Msk           (0x1UL << GUSBCFG_ULPIEVBUSD_Pos)        // 0x00100000
#define GUSBCFG_ULPIEVBUSD               GUSBCFG_ULPIEVBUSD_Msk                   // ULPI External VBUS Drive
#define GUSBCFG_ULPIEVBUSI_Pos           (21U)
#define GUSBCFG_ULPIEVBUSI_Msk           (0x1UL << GUSBCFG_ULPIEVBUSI_Pos)        // 0x00200000
#define GUSBCFG_ULPIEVBUSI               GUSBCFG_ULPIEVBUSI_Msk                   // ULPI external VBUS indicator
#define GUSBCFG_FHMOD_Pos                (29U)
#define GUSBCFG_FHMOD_Msk                (0x1UL << GUSBCFG_FHMOD_Pos)             // 0x20000000
#define GUSBCFG_FHMOD                    GUSBCFG_FHMOD_Msk                        // Forced host mode
#define GUSBCFG_FDMOD_Pos                (30U)
#define GUSBCFG_FDMOD_Msk                (0x1UL << GUSBCFG_FDMOD_Pos)             // 0x40000000
#define GUSBCFG_FDMOD                    GUSBCFG_FDMOD_Msk                        // Forced peripheral mode

/********************  Bit definition for GRSTCTL register  ********************/
#define GRSTCTL_CSRST_Pos                (0U)
#define GRSTCTL_CSRST_Msk                (0x1UL << GRSTCTL_CSRST_Pos)             // 0x00000001
#define GRSTCTL_CSRST                    GRSTCTL_CSRST_Msk                        // Core soft reset
#define GRSTCTL_RXFFLSH_Pos              (4U)
#define GRSTCTL_RXFFLSH_Msk              (0x1UL << GRSTCTL_RXFFLSH_Pos)           // 0x00000010
#define GRSTCTL_RXFFLSH                  GRSTCTL_RXFFLSH_Msk                      // RxFIFO flush
#define GRSTCTL_TXFFLSH_Pos              (5U)
#define GRSTCTL_TXFFLSH_Msk              (0x1UL << GRSTCTL_TXFFLSH_Pos)           // 0x00000020
#define GRSTCTL_TXFFLSH                  GRSTCTL_TXFFLSH_Msk                      // TxFIFO flush
#define GRSTCTL_TXFNUM_Pos               (6U)
#define GRSTCTL_CSRST_DONE_Pos           (29)
#define GRSTCTL_CSRST_DONE               (1u << GRSTCTL_CSRST_DONE_Pos)         // Reset Done, only available from v4.20a
#define GRSTCTL_AHBIDL_Pos               (31U)
#define GRSTCTL_AHBIDL_Msk               (0x1UL << GRSTCTL_AHBIDL_Pos)            // 0x80000000
#define GRSTCTL_AHBIDL                   GRSTCTL_AHBIDL_Msk                       // AHB master idle

/********************  Bit definition for DIEPMSK register  ********************/
#define DIEPMSK_XFRCM_Pos                (0U)
#define DIEPMSK_XFRCM_Msk                (0x1UL << DIEPMSK_XFRCM_Pos)             // 0x00000001
#define DIEPMSK_XFRCM                    DIEPMSK_XFRCM_Msk                        // Transfer completed interrupt mask
#define DIEPMSK_TOM_Pos                  (3U)
#define DIEPMSK_TOM_Msk                  (0x1UL << DIEPMSK_TOM_Pos)               // 0x00000008
#define DIEPMSK_TOM                      DIEPMSK_TOM_Msk                          // Timeout condition mask (nonisochronous endpoints)

/********************  Bit definition for HPTXSTS register  ********************/

/********************  Bit definition for HAINT register  ********************/

/********************  Bit definition for DOEPMSK register  ********************/
#define DOEPMSK_XFRCM_Pos                (0U)
#define DOEPMSK_XFRCM_Msk                (0x1UL << DOEPMSK_XFRCM_Pos)             // 0x00000001
#define DOEPMSK_XFRCM                    DOEPMSK_XFRCM_Msk                        // Transfer completed interrupt mask
#define DOEPMSK_STUPM_Pos                (3U)
#define DOEPMSK_STUPM_Msk                (0x1UL << DOEPMSK_STUPM_Pos)             // 0x00000008
#define DOEPMSK_STUPM                    DOEPMSK_STUPM_Msk                        // SETUP phase done mask

/********************  Bit definition for GINTSTS register  ********************/
#define GINTSTS_OTGINT_Pos               (2U)
#define GINTSTS_OTGINT_Msk               (0x1UL << GINTSTS_OTGINT_Pos)            // 0x00000004
#define GINTSTS_OTGINT                   GINTSTS_OTGINT_Msk                       // OTG interrupt
#define GINTSTS_SOF_Pos                  (3U)
#define GINTSTS_SOF_Msk                  (0x1UL << GINTSTS_SOF_Pos)               // 0x00000008
#define GINTSTS_SOF                      GINTSTS_SOF_Msk                          // Start of frame
#define GINTSTS_RXFLVL_Pos               (4U)
#define GINTSTS_RXFLVL_Msk               (0x1UL << GINTSTS_RXFLVL_Pos)            // 0x00000010
#define GINTSTS_RXFLVL                   GINTSTS_RXFLVL_Msk                       // RxFIFO nonempty
#define GINTSTS_BOUTNAKEFF_Pos           (7U)
#define GINTSTS_BOUTNAKEFF_Msk           (0x1UL << GINTSTS_BOUTNAKEFF_Pos)        // 0x00000080
#define GINTSTS_USBSUSP_Pos              (11U)
#define GINTSTS_USBSUSP_Msk              (0x1UL << GINTSTS_USBSUSP_Pos)           // 0x00000800
#define GINTSTS_USBSUSP                  GINTSTS_USBSUSP_Msk                      // USB suspend
#define GINTSTS_USBRST_Pos               (12U)
#define GINTSTS_USBRST_Msk               (0x1UL << GINTSTS_USBRST_Pos)            // 0x00001000
#define GINTSTS_USBRST                   GINTSTS_USBRST_Msk                       // USB reset
#define GINTSTS_ENUMDNE_Pos              (13U)
#define GINTSTS_ENUMDNE_Msk              (0x1UL << GINTSTS_ENUMDNE_Pos)           // 0x00002000
#define GINTSTS_ENUMDNE                  GINTSTS_ENUMDNE_Msk                      // Enumeration done
#define GINTSTS_IEPINT_Pos               (18U)
#define GINTSTS_IEPINT_Msk               (0x1UL << GINTSTS_IEPINT_Pos)            // 0x00040000
#define GINTSTS_IEPINT                   GINTSTS_IEPINT_Msk                       // IN endpoint interrupt
#define GINTSTS_IISOIXFR_Pos             (20U)
#define GINTSTS_IISOIXFR_Msk             (0x1UL << GINTSTS_IISOIXFR_Pos)          // 0x00100000
#define GINTSTS_IISOIXFR                 GINTSTS_IISOIXFR_Msk                     // Incomplete isochronous IN transfer
#define GINTSTS_WKUINT_Pos               (31U)
#define GINTSTS_WKUINT_Msk               (0x1UL << GINTSTS_WKUINT_Pos)            // 0x80000000
#define GINTSTS_WKUINT                   GINTSTS_WKUINT_Msk                       // Resume/remote wakeup detected interrupt

/********************  Bit definition for GINTMSK register  ********************/
#define GINTMSK_OTGINT_Pos               (2U)
#define GINTMSK_OTGINT_Msk               (0x1UL << GINTMSK_OTGINT_Pos)            // 0x00000004
#define GINTMSK_OTGINT                   GINTMSK_OTGINT_Msk                       // OTG interrupt mask
#define GINTMSK_SOFM_Pos                 (3U)
#define GINTMSK_SOFM_Msk                 (0x1UL << GINTMSK_SOFM_Pos)              // 0x00000008
#define GINTMSK_SOFM                     GINTMSK_SOFM_Msk                         // Start of frame mask
#define GINTMSK_RXFLVLM_Pos              (4U)
#define GINTMSK_RXFLVLM_Msk              (0x1UL << GINTMSK_RXFLVLM_Pos)           // 0x00000010
#define GINTMSK_RXFLVLM                  GINTMSK_RXFLVLM_Msk                      // Receive FIFO nonempty mask
#define GINTMSK_USBSUSPM_Pos             (11U)
#define GINTMSK_USBSUSPM_Msk             (0x1UL << GINTMSK_USBSUSPM_Pos)          // 0x00000800
#define GINTMSK_USBSUSPM                 GINTMSK_USBSUSPM_Msk                     // USB suspend mask
#define GINTMSK_USBRST_Pos               (12U)
#define GINTMSK_USBRST_Msk               (0x1UL << GINTMSK_USBRST_Pos)            // 0x00001000
#define GINTMSK_USBRST                   GINTMSK_USBRST_Msk                       // USB reset mask
#define GINTMSK_ENUMDNEM_Pos             (13U)
#define GINTMSK_ENUMDNEM_Msk             (0x1UL << GINTMSK_ENUMDNEM_Pos)          // 0x00002000
#define GINTMSK_ENUMDNEM                 GINTMSK_ENUMDNEM_Msk                     // Enumeration done mask
#define GINTMSK_IEPINT_Pos               (18U)
#define GINTMSK_IEPINT_Msk               (0x1UL << GINTMSK_IEPINT_Pos)            // 0x00040000
#define GINTMSK_IEPINT                   GINTMSK_IEPINT_Msk                       // IN endpoints interrupt mask
#define GINTMSK_OEPINT_Pos               (19U)
#define GINTMSK_OEPINT_Msk               (0x1UL << GINTMSK_OEPINT_Pos)            // 0x00080000
#define GINTMSK_OEPINT                   GINTMSK_OEPINT_Msk                       // OUT endpoints interrupt mask
#define GINTMSK_IISOIXFRM_Pos            (20U)
#define GINTMSK_IISOIXFRM_Msk            (0x1UL << GINTMSK_IISOIXFRM_Pos)         // 0x00100000
#define GINTMSK_IISOIXFRM                GINTMSK_IISOIXFRM_Msk                    // Incomplete isochronous IN transfer mask
#define GINTMSK_WUIM_Pos                 (31U)
#define GINTMSK_WUIM_Msk                 (0x1UL << GINTMSK_WUIM_Pos)              // 0x80000000
#define GINTMSK_WUIM                     GINTMSK_WUIM_Msk                         // Resume/remote wakeup detected interrupt mask

/********************  Bit definition for DAINT register  ********************/
#define DAINT_IEPINT_Pos                 (0U)
#define DAINT_OEPINT_Pos                 (16U)

/********************  Bit definition for HAINTMSK register  ********************/

/********************  Bit definition for GRXSTSP register  ********************/

/********************  Bit definition for DAINTMSK register  ********************/
#define DAINTMSK_IEPM_Pos                (0U)
#define DAINTMSK_OEPM_Pos                (16U)

#define DAINT_SHIFT(_dir)                (((_dir) == TUSB_DIR_IN) ? 0 : 16)

/********************  Bit definition for GRXFSIZ register  ********************/

/********************  Bit definition for DVBUSDIS register  ********************/

/********************  Bit definition for OTG register  ********************/

/********************  Bit definition for DVBUSPULSE register  ********************/

/********************  Bit definition for GNPTXSTS register  ********************/

/********************  Bit definition for DTHRCTL register  ********************/

/********************  Bit definition for DIEPEMPMSK register  ********************/

/********************  Bit definition for DEACHINT register  ********************/

/********************  Bit definition for GCCFG register  ********************/

// GUID < 0x2000: VBUSASEN, VBUSBSEN, NOVBUSSENS bits
// GUID < 0x2000: end

// TODO: stm32u5a5 SDEN is 22nd bit, conflict with 20th bit above
// #define STM32_GCCFG_SDEN_Pos             (22U)
// #define STM32_GCCFG_SDEN_Msk             (0x1U << STM32_GCCFG_SDEN_Pos)             // 0x00400000
// #define STM32_GCCFG_SDEN                 STM32_GCCFG_SDEN_Msk                       // Secondary detection (PD) mode enable

// GUID >= 0x5000 use femtoPHY: VBVALOVA, VBVALEXTOEN, PULLDOWNEN
// GUID >= 0x5000: end

/********************  Bit definition for DEACHINTMSK register  ********************/

/********************  Bit definition for CID register  ********************/

/********************  Bit definition for GLPMCFG register  ********************/

// GDFIFOCFG
#define GDFIFOCFG_EPINFOBASE_SHIFT  16

/********************  Bit definition for DIEPEACHMSK1 register  ********************/

/********************  Bit definition for HPRT register  ********************/

/********************  Bit definition for DOEPEACHMSK1 register  ********************/

/********************  Bit definition for HPTXFSIZ register  ********************/

/********************  Bit definition for DIEPCTL register  ********************/
#define DIEPCTL0_MPSIZ_Pos               (0U)
#define DIEPCTL0_MPSIZ_Msk               (0x3UL << DIEPCTL0_MPSIZ_Pos)            // 0x00000003
#define DIEPCTL_USBAEP_Pos               (15U)
#define DIEPCTL_USBAEP_Msk               (0x1UL << DIEPCTL_USBAEP_Pos)            // 0x00008000
#define DIEPCTL_USBAEP                   DIEPCTL_USBAEP_Msk                       // USB active endpoint
#define DIEPCTL_SNAK_Pos                 (27U)
#define DIEPCTL_SNAK_Msk                 (0x1UL << DIEPCTL_SNAK_Pos)              // 0x08000000
#define DIEPCTL_SNAK                     DIEPCTL_SNAK_Msk                         // Set NAK
#define DIEPCTL_EPDIS_Pos                (30U)
#define DIEPCTL_EPDIS_Msk                (0x1UL << DIEPCTL_EPDIS_Pos)             // 0x40000000
#define DIEPCTL_EPDIS                    DIEPCTL_EPDIS_Msk                        // Endpoint disable

/********************  Bit definition for HCCHAR register  ********************/

/********************  Bit definition for HCSPLT register  ********************/

/********************  Bit definition for HCINT register  ********************/

/********************  Bit definition for DIEPINT register  ********************/
#define DIEPINT_EPDISD_Pos               (1U)
#define DIEPINT_EPDISD_Msk               (0x1UL << DIEPINT_EPDISD_Pos)            // 0x00000002
#define DIEPINT_EPDISD                   DIEPINT_EPDISD_Msk                       // Endpoint disabled interrupt
#define DIEPINT_INEPNE_Pos               (6U)
#define DIEPINT_INEPNE_Msk               (0x1UL << DIEPINT_INEPNE_Pos)            // 0x00000040
#define DIEPINT_INEPNE                   DIEPINT_INEPNE_Msk                       // IN endpoint NAK effective

/********************  Bit definition for DIEPTSIZ register  ********************/
                                                                                  /********************  Bit definition for HCTSIZ register  ********************/

/********************  Bit definition for DIEPDMA register  ********************/

/********************  Bit definition for HCDMA register  ********************/

                                                                                  /********************  Bit definition for DTXFSTS register  ********************/
#define DTXFSTS_INEPTFSAV_Pos            (0U)
#define DTXFSTS_INEPTFSAV_Msk            (0xFFFFUL << DTXFSTS_INEPTFSAV_Pos)      // 0x0000FFFF

                                                                                  /********************  Bit definition for DIEPTXF register  ********************/
#define DIEPTXF_INEPTXFD_Pos             (16U)

/********************  Bit definition for Common EPCTL register  ********************/
#define EPCTL_USBAEP_Pos               (15U)
#define EPCTL_USBAEP_Msk               (0x1UL << EPCTL_USBAEP_Pos)            // 0x00008000
#define EPCTL_USBAEP                   EPCTL_USBAEP_Msk                       // USB active endpoint
#define EPCTL_STALL_Pos                (21U)
#define EPCTL_STALL_Msk                (0x1UL << EPCTL_STALL_Pos)             // 0x00200000
#define EPCTL_STALL                    EPCTL_STALL_Msk                        // STALL handshake
#define EPCTL_SNAK_Pos                 (27U)
#define EPCTL_SNAK_Msk                 (0x1UL << EPCTL_SNAK_Pos)              // 0x08000000
#define EPCTL_SNAK                     EPCTL_SNAK_Msk                         // Set NAK
#define EPCTL_SD0PID_SEVNFRM_Pos       (28U)
#define EPCTL_SD0PID_SEVNFRM_Msk       (0x1UL << EPCTL_SD0PID_SEVNFRM_Pos)    // 0x10000000
#define EPCTL_SD0PID_SEVNFRM           EPCTL_SD0PID_SEVNFRM_Msk               // Set DATA0 PID
#define EPCTL_EPDIS_Pos                (30U)
#define EPCTL_EPDIS_Msk                (0x1UL << EPCTL_EPDIS_Pos)             // 0x40000000
#define EPCTL_EPDIS                    EPCTL_EPDIS_Msk                        // Endpoint disable
#define EPCTL_EPENA_Pos                (31U)
#define EPCTL_EPENA_Msk                (0x1UL << EPCTL_EPENA_Pos)             // 0x80000000
#define EPCTL_EPENA                    EPCTL_EPENA_Msk                        // Endpoint enable

/********************  Bit definition for DOEPCTL register  ********************/
#define DOEPCTL0_MPSIZ_Pos               (0U)
#define DOEPCTL0_MPSIZ_Msk               (0x3UL << DOEPCTL0_MPSIZ_Pos)            // 0x00000003
#define DOEPCTL_USBAEP_Pos               (15U)
#define DOEPCTL_USBAEP_Msk               (0x1UL << DOEPCTL_USBAEP_Pos)            // 0x00008000
#define DOEPCTL_USBAEP                   DOEPCTL_USBAEP_Msk                       // USB active endpoint
#define DOEPCTL_SNAK_Pos                 (27U)
#define DOEPCTL_SNAK_Msk                 (0x1UL << DOEPCTL_SNAK_Pos)              // 0x08000000
#define DOEPCTL_SNAK                     DOEPCTL_SNAK_Msk                         // Set NAK
#define DOEPCTL_EPDIS_Pos                (30U)
#define DOEPCTL_EPDIS_Msk                (0x1UL << DOEPCTL_EPDIS_Pos)             // 0x40000000
#define DOEPCTL_EPDIS                    DOEPCTL_EPDIS_Msk                        // Endpoint disable
#define DOEPCTL_EPENA_Pos                (31U)
#define DOEPCTL_EPENA_Msk                (0x1UL << DOEPCTL_EPENA_Pos)             // 0x80000000
#define DOEPCTL_EPENA                    DOEPCTL_EPENA_Msk                        // Endpoint enable

/********************  Bit definition for DOEPINT register  ********************/
#define DOEPINT_XFRC_Pos                 (0U)
#define DOEPINT_XFRC_Msk                 (0x1UL << DOEPINT_XFRC_Pos)              // 0x00000001
#define DOEPINT_XFRC                     DOEPINT_XFRC_Msk                         // Transfer completed interrupt
#define DOEPINT_EPDISD_Pos               (1U)
#define DOEPINT_EPDISD_Msk               (0x1UL << DOEPINT_EPDISD_Pos)            // 0x00000002
#define DOEPINT_EPDISD                   DOEPINT_EPDISD_Msk                       // Endpoint disabled interrupt

#define DOEPINT_SETUP_Pos                (3U)
#define DOEPINT_SETUP_Msk                (0x1UL << DOEPINT_SETUP_Pos)             // 0x00000008
#define DOEPINT_SETUP                    DOEPINT_SETUP_Msk                        // SETUP phase done

#define DOEPINT_STSPHSRX_Pos             (5U)
#define DOEPINT_STSPHSRX_Msk             (0x1UL << DOEPINT_STSPHSRX_Pos)          // 0x00000020
#define DOEPINT_STSPHSRX                  DOEPINT_STSPHSRX_Msk                    // Status Phase Received For Control Write

#define DOEPINT_STPKTRX_Pos              (15U)
#define DOEPINT_STPKTRX_Msk              (0x1UL << DOEPINT_STPKTRX_Pos)           // 0x00008000
#define DOEPINT_STPKTRX                  DOEPINT_STPKTRX_Msk                      // Setup Packet Received

/********************  Bit definition for DOEPTSIZ register  ********************/

#define DOEPTSIZ_STUPCNT_Pos             (29U)

/********************  Bit definition for PCGCTL register  ********************/
#define PCGCCTL_RSTPDWNMODULE            TU_BIT(3)
#define PCGCCTL_PWRCLMP                  TU_BIT(2)
#define PCGCCTL_GATEHCLK                 TU_BIT(1)
#define PCGCCTL_STOPPCLK                 TU_BIT(0)

#endif
