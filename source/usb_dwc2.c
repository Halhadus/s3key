/* Modified for S3Key: local ESP32-S3 implementation. */
/*
 * SPDX-FileCopyrightText: Copyright (c) 2019 William D. Jones
 * SPDX-FileCopyrightText: Copyright (c) 2019 Ha Thach (tinyusb.org)
 * SPDX-FileCopyrightText: Copyright (c) 2020 Jan Duempelmann
 * SPDX-FileCopyrightText: Copyright (c) 2020 Reinhard Panhuber
 * SPDX-License-Identifier: MIT
 *
 */

#include "usb_config.h"

// Debug level for DWC2
#define DWC2_DEBUG    2

#include "usb_dcd.h"
#include "usb_device.h"
#include "usb_device_private.h"
#include "usb_dwc2_common.h"
#include "usb_fifo_io.h"
#include "soc/usb_wrap_struct.h"

//--------------------------------------------------------------------+
// MACRO TYPEDEF CONSTANT ENUM
//--------------------------------------------------------------------+
typedef struct {
  uint8_t* buffer;
  uint16_t total_len;
  uint16_t max_size;
  uint16_t rx_remaining; // slave OUT: bytes the transfer has left, a longer packet is cut to it
} xfer_ctl_t;

// This variable is modified from ISR context, so it must be protected by critical section
static xfer_ctl_t xfer_status[DWC2_EP_MAX][2];
#define XFER_CTL_BASE(_ep, _dir) (&xfer_status[_ep][_dir])

// Allocated OUT packets that size the shared RX FIFO, in words
typedef struct {
  uint16_t largest;      // largest OUT packet of any endpoint, EP0 included
  uint16_t bulk;         // largest bulk OUT packet
  uint16_t periodic[2];  // 2 largest interrupt OUT packets
} dfifo_rx_t;

typedef struct {

  // EP0 transfers are limited to 1 packet - larger sizes has to be split
  uint16_t ep0_pending[2];  // Index determines direction as tusb_dir_t type
  uint16_t dfifo_top;      // top free location in DFIFO in words
  uint16_t tx_allocated;   // bitmap of IN endpoints holding a TX FIFO in this configuration
  uint8_t  tx_fifo_count;  // implemented TX FIFOs, 0 = not limited
  dfifo_rx_t rx;

  // SOF enabling flag - required for SOF to not get disabled in ISR when SOF was enabled by
  bool sof_en;
} dcd_data_t;

static dcd_data_t _dcd_data;

#define DWC2_SETUP_BUFFER_SIZE 8

CFG_TUD_MEM_SECTION static struct {
  TUD_EPBUF_DEF(setup_buffer, DWC2_SETUP_BUFFER_SIZE);
} _dcd_usbbuf;
static uint8_t * const setup_buffer_data = _dcd_usbbuf.setup_buffer;

static tud_configure_dwc2_t _tud_cfg = CFG_TUD_CONFIGURE_DWC2_DEFAULT;

TU_ATTR_ALWAYS_INLINE static inline uint8_t dwc2_ep_count(const dwc2_regs_t* dwc2) {
  const dwc2_ghwcfg2_t ghwcfg2 = {.value = dwc2->ghwcfg2};
  return ghwcfg2.num_dev_ep + 1;
}

//--------------------------------------------------------------------+
//
//--------------------------------------------------------------------+
TU_ATTR_ALWAYS_INLINE static inline bool edpt_is_enabled(dwc2_dep_t* dep) {
  return (dep->ctl & EPCTL_EPENA) != 0;
}

static uint16_t epin_write_tx_fifo(dwc2_regs_t *dwc2, uint8_t epnum);

//--------------------------------------------------------------------+
// Data FIFO
//--------------------------------------------------------------------+


/* Shared RX FIFO reserves two back-to-back bulk/interrupt packets; each IN endpoint owns a TX FIFO. */
static uint16_t calc_device_grxfsiz(const dfifo_rx_t* rx, uint8_t ep_count) {
  // 2 largest of {B, B, I1, I2}
  uint16_t p1 = rx->bulk;
  uint16_t p2 = rx->bulk;
  if (rx->periodic[0] > rx->bulk) {
    p1 = rx->periodic[0];
    p2 = tu_max16(rx->bulk, rx->periodic[1]);
  }
  const uint16_t pair = (uint16_t) ((p1 != 0 ? p1 + 1 : 0) + (p2 != 0 ? p2 + 1 : 0));

  uint16_t pkt_sz = tu_max16((uint16_t) (rx->largest + 1), pair);
  return (uint16_t) (13 + 1 + pkt_sz + 2 * ep_count);
}

// ESP32-S3 provides five IN FIFOs, including EP0.
static uint8_t dfifo_tx_count(uint8_t rhport) {
  uint8_t count = _dwc2_controller[rhport].ep_in_count;
  const dwc2_regs_t* dwc2 = DWC2_REG(rhport);
  const dwc2_ghwcfg4_t ghwcfg4 = {.value = dwc2->ghwcfg4};
  if (ghwcfg4.dedicated_fifos) {
    const uint8_t in_eps = (uint8_t) (ghwcfg4.num_dev_in_eps + 1);
    if (count == 0 || in_eps < count) {
      count = in_eps;
    }
  }
  return count;
}

// TX FIFO number is the IN endpoint number
TU_ATTR_ALWAYS_INLINE static inline bool dfifo_tx_exists(uint8_t fnum) {
  return _dcd_data.tx_fifo_count == 0 || fnum < _dcd_data.tx_fifo_count;
}

static bool dfifo_alloc(uint8_t rhport, uint8_t ep_addr, uint16_t packet_size, uint8_t xfer_type) {
  dwc2_regs_t* dwc2 = DWC2_REG(rhport);
  const dwc2_controller_t* dwc2_controller = &_dwc2_controller[rhport];
  const uint8_t ep_count = dwc2_controller->ep_count;
  const uint8_t epnum = tu_edpt_number(ep_addr);
  const uint8_t dir = tu_edpt_dir(ep_addr);

  TU_ASSERT(epnum < ep_count);

  uint16_t fifo_size = (uint16_t)tu_div_ceil(packet_size, 4);
  if (dir == TUSB_DIR_OUT) {
    // Calculate required size of RX FIFO
    dfifo_rx_t rx = _dcd_data.rx;
    rx.largest = tu_max16(rx.largest, fifo_size);
    if (xfer_type == TUSB_XFER_BULK) {
      rx.bulk = tu_max16(rx.bulk, fifo_size);
    } else if (xfer_type == TUSB_XFER_INTERRUPT) {
      if (fifo_size > rx.periodic[0]) {
        rx.periodic[1] = rx.periodic[0];
        rx.periodic[0] = fifo_size;
      } else if (fifo_size > rx.periodic[1]) {
        rx.periodic[1] = fifo_size;
      }
    }
    const uint16_t new_sz = calc_device_grxfsiz(&rx, ep_count);

    // If size_rx needs to be extended check if there is enough free space
    if (dwc2->grxfsiz < new_sz) {
      TU_ASSERT(new_sz <= _dcd_data.dfifo_top);
      dwc2->grxfsiz = new_sz; // Enlarge RX FIFO
    }
    _dcd_data.rx = rx;
  } else {
    if (!dfifo_tx_exists(epnum)) {
      // Only interrupt IN may open without one, e.g. arduino-esp32's never-sent CDC notification 0x85 on ESP32-S2/S3;
      // a bulk/iso data endpoint would accept bytes it can never send
      TU_ASSERT(xfer_type == TUSB_XFER_INTERRUPT);
      TU_LOG1("DWC2: EP %02X has no TX FIFO, transfers will be refused\r\n", ep_addr);
      return true;
    }

    // Enable double buffering if configured, only effective for non-periodic endpoints
    // Since we queue only 1 control transfer at a time, it's only applicable for bulk IN endpoints
    if (((_tud_cfg.bm_double_buffered & (1 << epnum)) != 0) && epnum > 0 && xfer_type == TUSB_XFER_BULK) {
      fifo_size *= 2;
    }

    // Both TXFD and TXSA are in unit of 32-bit words. DIEPTXF starts at FIFO #1.
    volatile uint32_t* txf = (epnum == 0) ? &dwc2->dieptxf0 : &dwc2->dieptxf[epnum - 1];

    // An endpoint re-opened without close (e.g. video SET_INTERFACE on a bulk endpoint) keeps its FIFO. Re-opening it
    // with a larger packet is not supported.
    if (tu_bit_test(_dcd_data.tx_allocated, epnum)) {
      TU_ASSERT(fifo_size <= (uint16_t) (*txf >> DIEPTXF_INEPTXFD_Pos));
      return true;
    }

    // Check if free space is available
    TU_ASSERT(_dcd_data.dfifo_top >= fifo_size + dwc2->grxfsiz);
    _dcd_data.dfifo_top -= fifo_size;
    _dcd_data.tx_allocated |= (uint16_t) TU_BIT(epnum);
    *txf = ((uint32_t) fifo_size << DIEPTXF_INEPTXFD_Pos) | _dcd_data.dfifo_top;
  }

  return true;
}

static void dfifo_device_init(uint8_t rhport) {
  const dwc2_controller_t* dwc2_controller = &_dwc2_controller[rhport];
  dwc2_regs_t* dwc2 = DWC2_REG(rhport);
  tu_memclr(&_dcd_data.rx, sizeof(_dcd_data.rx));
  _dcd_data.rx.largest = CFG_TUD_ENDPOINT0_SIZE / 4;
  _dcd_data.tx_allocated = 0;
  _dcd_data.tx_fifo_count = dfifo_tx_count(rhport);

  dwc2->grxfsiz = calc_device_grxfsiz(&_dcd_data.rx, dwc2_controller->ep_count);
  _dcd_data.dfifo_top = dwc2_controller->otg_dfifo_depth;
  dwc2->gdfifocfg = ((uint32_t) _dcd_data.dfifo_top << GDFIFOCFG_EPINFOBASE_SHIFT) | _dcd_data.dfifo_top;

  // Allocate FIFO for EP0 IN
  (void) dfifo_alloc(rhport, 0x80, CFG_TUD_ENDPOINT0_SIZE, TUSB_XFER_CONTROL);
}


//--------------------------------------------------------------------
// Endpoint
//--------------------------------------------------------------------
static void edpt_activate(uint8_t rhport, const tusb_desc_endpoint_t* p_endpoint_desc) {
  dwc2_regs_t* dwc2 = DWC2_REG(rhport);
  const uint8_t epnum = tu_edpt_number(p_endpoint_desc->bEndpointAddress);
  const uint8_t dir = tu_edpt_dir(p_endpoint_desc->bEndpointAddress);

  xfer_ctl_t* xfer = XFER_CTL_BASE(epnum, dir);
  xfer->max_size = tu_edpt_packet_size(p_endpoint_desc);

  // Endpoint control
  dwc2_depctl_t depctl = {.value = 0};
  depctl.mps = xfer->max_size;
  depctl.active = 1;
  depctl.type = p_endpoint_desc->bmAttributes.xfer;
  depctl.set_data0_iso_even = 1;
  if (dir == TUSB_DIR_IN) {
    depctl.tx_fifo_num = epnum;
  }

  dwc2_dep_t* dep = &dwc2->ep[dir == TUSB_DIR_IN ? 0 : 1][epnum];
  dep->ctl = depctl.value;
  usbd_spin_lock(false);
  dwc2->daintmsk |= TU_BIT(epnum + DAINT_SHIFT(dir));
  usbd_spin_unlock(false);
}

static void edpt_disable(uint8_t rhport, uint8_t ep_addr, bool stall, bool is_isr) {
  (void) rhport;

  dwc2_regs_t* dwc2 = DWC2_REG(rhport);
  const uint8_t epnum = tu_edpt_number(ep_addr);
  const uint8_t dir = tu_edpt_dir(ep_addr);
  dwc2_dep_t* dep = &dwc2->ep[dir == TUSB_DIR_IN ? 0 : 1][epnum];

  const uint32_t stall_mask = (stall ? EPCTL_STALL : 0);

  if (dir == TUSB_DIR_IN) {
    if (!edpt_is_enabled(dep)) {
      dep->diepctl |= DIEPCTL_SNAK | stall_mask;
    } else {
      // Stop transmitting packets and NAK IN xfers.
      dep->diepctl |= DIEPCTL_SNAK;
      dwc2_wait(&dep->diepint,DIEPINT_INEPNE,DIEPINT_INEPNE);

      // Disable the endpoint.
      dep->diepctl |= DIEPCTL_EPDIS | stall_mask;
      dwc2_wait(&dep->diepint,DIEPINT_EPDISD_Msk,DIEPINT_EPDISD_Msk);

      dep->diepint = DIEPINT_EPDISD;
    }

    // Flush the FIFO, and wait until we have confirmed it cleared.
    // TxFFlsh must not overlap another core's TX FIFO write (Databook v4.20a GRSTCTL.TxFFlsh)
    if (dfifo_tx_exists(epnum)) {
      usbd_spin_lock(is_isr);
      dfifo_flush_tx(dwc2, epnum);
      usbd_spin_unlock(is_isr);
    }
  } else {
    if (!edpt_is_enabled(dep) || epnum == 0) {
      // non-control not-enabled: stall if set
      // For EP0 Out, keep it enabled to receive SETUP packets
      dep->doepctl |= stall_mask;
    } else {
      // Asserting GONAK is required to STALL an OUT endpoint.
      // Simpler to use polling here, we don't use the "B"OUTNAKEFF interrupt
      // anyway, and it can't be cleared by user code. If this while loop never
      // finishes, we have bigger problems than just the stack.
      dwc2->dctl |= DCTL_SGONAK;
      dwc2_wait(&dwc2->gintsts,GINTSTS_BOUTNAKEFF_Msk,GINTSTS_BOUTNAKEFF_Msk);

      // Ditto here disable the endpoint.
      dep->doepctl |= DOEPCTL_EPDIS | stall_mask;
      dwc2_wait(&dep->doepint,DOEPINT_EPDISD_Msk,DOEPINT_EPDISD_Msk);

      dep->doepint = DOEPINT_EPDISD;

      // Allow other OUT endpoints to keep receiving.
      dwc2->dctl |= DCTL_CGONAK;
    }
  }

  // Clear ActEP
  if (!stall && epnum != 0) {
    dep->ctl &= ~EPCTL_USBAEP;
  }
}

// Since this function returns void, it is not possible to return a boolean success message
// We must make sure that this function is not called when the EP is disabled
// Must be called from critical section
static void edpt_schedule_packets(uint8_t rhport, const uint8_t epnum, const uint8_t dir) {
  dwc2_regs_t* dwc2 = DWC2_REG(rhport);
  xfer_ctl_t* const xfer = XFER_CTL_BASE(epnum, dir);
  dwc2_dep_t* dep = &dwc2->ep[dir == TUSB_DIR_IN ? 0 : 1][epnum];

  uint16_t num_packets;
  uint16_t total_bytes;

  // EP0 is limited to one packet per xfer
  if (epnum == 0) {
    total_bytes = tu_min16(_dcd_data.ep0_pending[dir], CFG_TUD_ENDPOINT0_SIZE);
    _dcd_data.ep0_pending[dir] -= total_bytes;
    num_packets = 1;
  } else {
    total_bytes = xfer->total_len;
    num_packets = (uint16_t)tu_div_ceil(total_bytes, xfer->max_size);
    if (num_packets == 0) {
      num_packets = 1; // zero length packet still count as 1
    }
  }

  // transfer size: A full OUT transfer (multiple packets, possibly) triggers XFRC.
  dwc2_ep_tsize_t deptsiz = {.value = 0};
  deptsiz.xfer_size = total_bytes;
  deptsiz.packet_count = num_packets;
  dep->tsiz = deptsiz.value;
  if (dir == TUSB_DIR_OUT) {
    xfer->rx_remaining = total_bytes;
  }

  // control
  dwc2_depctl_t depctl = {.value = dep->ctl};
  depctl.clear_nak = 1;
  depctl.enable = 1;

  {
    dep->diepctl = depctl.value; // enable endpoint

    if (dir == TUSB_DIR_IN && total_bytes != 0) {
      const uint16_t xferred_bytes = epin_write_tx_fifo(dwc2, epnum);

      // Enable TXFE interrupt if there are still data to be sent
      // EP0 only sends one packet at a time, so no need to check for EP0
      if ((epnum != 0) && (xfer->total_len - xferred_bytes > 0)) {
        // callers hold usbd_spin_lock, pairs with the clear in handle_epin_slave()
        dwc2->diepempmsk |= (1u << epnum);
      }
    }
  }
}

//--------------------------------------------------------------------
// Controller API
//--------------------------------------------------------------------
// optional dcd configuration, called by tud_configure()
bool dcd_configure(uint8_t rhport, uint32_t cfg_id, const void* cfg_param) {
  (void) rhport;
  TU_VERIFY(cfg_id == TUD_CFGID_DWC2 && cfg_param != NULL);

  const tud_configure_param_t* const cfg = (const tud_configure_param_t*) cfg_param;
  _tud_cfg = cfg->dwc2;
  return true;
}

bool dcd_init(uint8_t rhport, const tusb_rhport_init_t* rh_init) {
  TU_VERIFY(!rhport && rh_init && rh_init->role==TUSB_ROLE_DEVICE && rh_init->speed==TUSB_SPEED_FULL);

  tu_memclr(&_dcd_data, sizeof(_dcd_data));

  // Core Initialization
  dwc2_regs_t* dwc2 = DWC2_REG(rhport);
  TU_ASSERT(dwc2_core_init(dwc2));
  uint32_t dcfg=(dwc2->dcfg&~DCFG_DSPD_Msk)|(DCFG_DSPD_FS<<DCFG_DSPD_Pos);

  dcfg |= DCFG_NZLSOHSK; // send STALL back and discard if host send non-zlp during control status
  dwc2->dcfg = dcfg;


  dcd_disconnect(rhport);

  // Force device mode
  dwc2->gusbcfg = (dwc2->gusbcfg & ~GUSBCFG_FHMOD) | GUSBCFG_FDMOD;

  // OTG Ctrl
  uint32_t gotgctl = dwc2->gotgctl & ~GOTGCTL_AVALOEN; // Clear A-override
  if (!_tud_cfg.vbus_sensing) {
    gotgctl |= GOTGCTL_BVALOEN | GOTGCTL_BVALOVAL;     // force B Valid if not sensing VBus
  }
  dwc2->gotgctl = gotgctl;

  // Enable required interrupts
  dwc2->gintmsk |= GINTMSK_OTGINT | GINTMSK_USBRST | GINTMSK_ENUMDNEM | GINTMSK_WUIM;

  uint32_t gahbcfg = dwc2->gahbcfg;
  gahbcfg |= GAHBCFG_GINT; // Enable global interrupt
  dwc2->gahbcfg = gahbcfg;

  dcd_connect(rhport);
  return true;
}

bool dcd_deinit(uint8_t rhport) {
  dcd_disconnect(rhport);
  dwc2_core_deinit(DWC2_REG(rhport));
  return true;
}

void dcd_int_enable(uint8_t rhport) {
  dwc2_int_set(rhport, TUSB_ROLE_DEVICE, true);
}

void dcd_int_disable(uint8_t rhport) {
  dwc2_int_set(rhport, TUSB_ROLE_DEVICE, false);
}

void dcd_set_address(uint8_t rhport, uint8_t dev_addr) {
  dwc2_regs_t* dwc2 = DWC2_REG(rhport);
  dwc2->dcfg = (dwc2->dcfg & ~DCFG_DAD_Msk) | (dev_addr << DCFG_DAD_Pos);

  // Response with status after changing device address
  dcd_edpt_xfer(rhport, tu_edpt_addr(0, TUSB_DIR_IN), NULL, 0, false);
}

void dcd_remote_wakeup(uint8_t rhport) {
  (void) rhport;

  dwc2_regs_t* dwc2 = DWC2_REG(rhport);

  // set remote wakeup
  dwc2->dctl |= DCTL_RWUSIG;

  // enable SOF to detect bus resume
  usbd_spin_lock(false);
  dwc2->gintsts = GINTSTS_SOF;
  dwc2->gintmsk |= GINTMSK_SOFM;
  usbd_spin_unlock(false);

  // Per specs: remote wakeup signal bit must be clear within 1-15ms
  dwc2_remote_wakeup_delay();

  dwc2->dctl &= ~DCTL_RWUSIG;
}

void dcd_connect(uint8_t rhport) {
  dwc2_regs_t* dwc2 = DWC2_REG(rhport);

  if (rhport == 0) {
    usb_wrap_otg_conf_reg_t conf = USB_WRAP.otg_conf;
    conf.pad_pull_override = 0;
    conf.dp_pullup = 0;
    conf.dp_pulldown = 0;
    conf.dm_pullup = 0;
    conf.dm_pulldown = 0;
    USB_WRAP.otg_conf = conf;
  }

  dwc2->dctl &= ~DCTL_SDIS;
}

void dcd_disconnect(uint8_t rhport) {
  dwc2_regs_t* dwc2 = DWC2_REG(rhport);

  if (rhport == 0) {
    usb_wrap_otg_conf_reg_t conf = USB_WRAP.otg_conf;
    conf.pad_pull_override = 1;
    conf.dp_pullup = 0;
    conf.dp_pulldown = 1;
    conf.dm_pullup = 0;
    conf.dm_pulldown = 1;
    USB_WRAP.otg_conf = conf;
  }

  dwc2->dctl |= DCTL_SDIS;
}

void dcd_sof_enable(uint8_t rhport, bool en) {
  (void) rhport;
  dwc2_regs_t* dwc2 = DWC2_REG(rhport);

  usbd_spin_lock(false);
  _dcd_data.sof_en = en;

  if (en) {
    dwc2->gintsts = GINTSTS_SOF;
    dwc2->gintmsk |= GINTMSK_SOFM;
  } else {
    dwc2->gintmsk &= ~GINTMSK_SOFM;
  }
  usbd_spin_unlock(false);
}

/*------------------------------------------------------------------*/
/* DCD Endpoint port
 *------------------------------------------------------------------*/

bool dcd_edpt_open(uint8_t rhport, tusb_desc_endpoint_t const* desc_edpt) {
  TU_VERIFY(!rhport && desc_edpt && (desc_edpt->bmAttributes.xfer==TUSB_XFER_BULK || desc_edpt->bmAttributes.xfer==TUSB_XFER_INTERRUPT));
  TU_ASSERT(dfifo_alloc(rhport, desc_edpt->bEndpointAddress, tu_edpt_packet_size(desc_edpt),
                       desc_edpt->bmAttributes.xfer));
  edpt_activate(rhport, desc_edpt);
  return true;
}

// Close all non-control endpoints, cancel all pending transfers if any.
void dcd_edpt_close_all(uint8_t rhport) {
  dwc2_regs_t* dwc2 = DWC2_REG(rhport);
  uint8_t const ep_count = _dwc2_controller[rhport].ep_count;

  usbd_spin_lock(false);

  // Disable non-control interrupt
  dwc2->daintmsk = (1 << DAINTMSK_OEPM_Pos) | (1 << DAINTMSK_IEPM_Pos);
  dwc2->diepempmsk = 0;

  for (uint8_t n = 1; n < ep_count; n++) {
    for (uint8_t d = 0; d < 2; d++) {
      dwc2_dep_t* dep = &dwc2->ep[d][n];
      if (edpt_is_enabled(dep)) {
        dep->ctl |= EPCTL_SNAK | EPCTL_EPDIS;
      } else if (d == 0 && !dfifo_tx_exists(n)) {
        // No TX FIFO, so never enabled and never disabled above; deactivate it as edpt_disable() does
        dep->ctl &= ~EPCTL_USBAEP;
      }
      xfer_status[n][1-d].max_size = 0;
    }
  }

  dfifo_flush_tx(dwc2, 0x10); // all tx fifo
  dfifo_flush_rx(dwc2);
  dfifo_device_init(rhport); // re-init dfifo

  usbd_spin_unlock(false);
}

bool dcd_edpt_xfer(uint8_t rhport, uint8_t ep_addr, uint8_t* buffer, uint16_t total_bytes, bool is_isr) {
  (void) is_isr;
  uint8_t const epnum = tu_edpt_number(ep_addr);
  uint8_t const dir = tu_edpt_dir(ep_addr);
  xfer_ctl_t* xfer = XFER_CTL_BASE(epnum, dir);
  bool ret;

  usbd_spin_lock(is_isr);

  if (xfer->max_size == 0 || (dir == TUSB_DIR_IN && !dfifo_tx_exists(epnum))) {
    ret = false;  // Endpoint is closed or has no TX FIFO
  } else {
    xfer->buffer = buffer;
    xfer->total_len = total_bytes;

    // EP0 can only handle one packet
    if (epnum == 0) {
      _dcd_data.ep0_pending[dir] = total_bytes;
    }

    // Schedule packets to be sent within interrupt
    edpt_schedule_packets(rhport, epnum, dir);
    ret = true;
  }

  usbd_spin_unlock(is_isr);

  return ret;
}

void dcd_edpt_stall(uint8_t rhport, uint8_t ep_addr) {
  edpt_disable(rhport, ep_addr, true, false);
}

void dcd_edpt_clear_stall(uint8_t rhport, uint8_t ep_addr) {
  dwc2_regs_t* dwc2 = DWC2_REG(rhport);
  uint8_t const epnum = tu_edpt_number(ep_addr);
  uint8_t const dir = tu_edpt_dir(ep_addr);
  dwc2_dep_t* dep = &dwc2->ep[dir == TUSB_DIR_IN ? 0 : 1][epnum];

  // Clear stall and reset data toggle
  dep->ctl &= ~EPCTL_STALL;
  dep->ctl |= EPCTL_SD0PID_SEVNFRM;
}

//--------------------------------------------------------------------
// Interrupt Handler
//--------------------------------------------------------------------

// 7.4.1 Initialization on USB Reset
// Must be called from critical section
static void handle_bus_reset(uint8_t rhport) {
  dwc2_regs_t *dwc2 = DWC2_REG(rhport);
  const uint8_t ep_count =  dwc2_ep_count(dwc2);

  dwc2->diepempmsk = 0;
  tu_memclr(xfer_status, sizeof(xfer_status));

  _dcd_data.ep0_pending[TUSB_DIR_OUT] = 0;
  _dcd_data.ep0_pending[TUSB_DIR_IN] = 0;
  _dcd_data.sof_en = false;

  // 1. NAK for all OUT endpoints
  for (uint8_t n = 0; n < ep_count; n++) {
    dwc2->epout[n].doepctl |= DOEPCTL_SNAK;
  }

  // Disable all IN endpoints
  for (uint8_t n = 0; n < ep_count; n++) {
    dwc2_dep_t* dep = &dwc2->epin[n];
    if (edpt_is_enabled(dep)) {
      dep->diepctl |= DIEPCTL_SNAK | DIEPCTL_EPDIS;
    }
  }

  // 2. Set up interrupt mask for EP0
  dwc2->daintmsk = TU_BIT(DAINTMSK_OEPM_Pos) | TU_BIT(DAINTMSK_IEPM_Pos);
  dwc2->doepmsk = DOEPMSK_STUPM | DOEPMSK_XFRCM;
  dwc2->diepmsk = DIEPMSK_TOM | DIEPMSK_XFRCM;

  // 4. Set up DFIFO
  dfifo_flush_tx(dwc2, 0x10); // all tx fifo
  dfifo_flush_rx(dwc2);
  dfifo_device_init(rhport);

  // 5. Reset device address
  dwc2_dcfg_t dcfg = {.value = dwc2->dcfg};
  dcfg.address = 0;
  dwc2->dcfg = dcfg.value;


  // 6. Configure maximum packet size for EP0
  uint8_t mps = 0;
  switch (CFG_TUD_ENDPOINT0_SIZE) {
    case 8: mps = 3; break;
    case 16: mps = 2; break;
    case 32: mps = 1; break;
    case 64: mps = 0; break;
    default: mps = 0; break;
  }

  dwc2->epin[0].ctl &= ~DIEPCTL0_MPSIZ_Msk;
  dwc2->epout[0].ctl &= ~DOEPCTL0_MPSIZ_Msk;
  dwc2->epin[0].ctl |= mps << DIEPCTL0_MPSIZ_Pos;
  dwc2->epout[0].ctl |= mps << DOEPCTL0_MPSIZ_Pos;

  xfer_status[0][TUSB_DIR_OUT].max_size = CFG_TUD_ENDPOINT0_SIZE;
  xfer_status[0][TUSB_DIR_IN].max_size = CFG_TUD_ENDPOINT0_SIZE;

  uint32_t gintmsk = GINTMSK_OTGINT | GINTMSK_IEPINT;
  dwc2->epout[0].doeptsiz |= (3 << DOEPTSIZ_STUPCNT_Pos);

  dwc2->gintmsk |= gintmsk;
}

static void handle_enum_done(uint8_t rhport) {
  dwc2_regs_t *dwc2 = DWC2_REG(rhport);
  const dwc2_dsts_t dsts = {.value = dwc2->dsts};
  tusb_speed_t speed;
  switch (dsts.enum_speed) {
    case DCFG_SPEED_HIGH:
      speed = TUSB_SPEED_HIGH;
    break;

    case DCFG_SPEED_LOW:
      speed = TUSB_SPEED_LOW;
    break;

    case DCFG_SPEED_FULL_30_60MHZ:
    case DCFG_SPEED_FULL_48MHZ:
    default:
      speed = TUSB_SPEED_FULL;
    break;
  }

  dcd_event_bus_reset(rhport, speed, true);
}

static uint16_t epin_write_tx_fifo(dwc2_regs_t *dwc2, uint8_t epnum) {
  dwc2_dep_t *const epin = &dwc2->ep[0][epnum];
  xfer_ctl_t *const xfer = XFER_CTL_BASE(epnum, TUSB_DIR_IN);

  dwc2_ep_tsize_t tsiz           = {.value = epin->tsiz};
  const uint16_t  remain_packets = tsiz.packet_count;

  uint16_t total_bytes_written = 0;
  // Process every single packet (only whole packets can be written to fifo)
  for (uint16_t i = 0; i < remain_packets; i++) {
    tsiz.value                  = epin->tsiz;
    const uint16_t remain_bytes = (uint16_t)tsiz.xfer_size;
    const uint16_t xact_bytes   = tu_min16(remain_bytes, xfer->max_size);

    // Check if dtxfsts has enough space available
    if (xact_bytes > ((epin->dtxfsts & DTXFSTS_INEPTFSAV_Msk) << 2)) {
      break;
    }

    // Push packet to Tx-FIFO
    volatile uint32_t *tx_fifo = dwc2->fifo[epnum];
    {
      usb_fifo_write(tx_fifo,xfer->buffer,xact_bytes);
      xfer->buffer += xact_bytes;
    }
    total_bytes_written += xact_bytes;
  }
  return total_bytes_written;
}

// Process shared receive FIFO, this interrupt is only used in Slave mode
static void handle_rxflvl_irq(uint8_t rhport) {
  dwc2_regs_t* dwc2 = DWC2_REG(rhport);
  const volatile uint32_t* rx_fifo = dwc2->fifo[0];

  // DWC2 v3.10a (e.g. STM32L476) emits an extra EP0 RX_COMPLETE that is NOT a real OUT data transfer completion, in two
  // situations - each flagged by a DOEPINT bit set on that word:
  // - DOEPINT.STPKTRX (Setup Packet Received): pushed between SETUP_RX and SETUP_DONE of every control transfer.
  // - DOEPINT.STSPHSRX (Status Phase Received for control write): pushed after the OUT data stage when the host
  //   starts the IN status phase.
  // Both are dropped in the RX_COMPLETE case below, clearing the flag (W1C) so a latched STSPHSRX
  // does not block the core from emitting the next SETUP_DONE. usbd still processes the real OUT data
  // and queues the IN status ZLP itself - the core does not auto-complete the control-write status.
  const bool quirk_v310a = (dwc2->gsnpsid == DWC2_CORE_REV_3_10a);

  // Pop control word off FIFO
  const dwc2_grxstsp_t grxstsp = {.value = dwc2->grxstsp};
  const uint8_t packet_status = grxstsp.packet_status;
  const uint8_t epnum = grxstsp.ep_ch_num;

  dwc2_dep_t* epout = &dwc2->epout[epnum];

  switch (packet_status) {
    case GRXSTS_PKTSTS_GLOBAL_OUT_NAK:
      // Global OUT NAK: do nothing
      break;

    case GRXSTS_PKTSTS_SETUP_RX: {
      // Setup packet received
      uint32_t * setup = (uint32_t*)(uintptr_t) setup_buffer_data;
      // We can receive up to three setup packets in succession, but only the last one is valid.
      setup[0] = (*rx_fifo);
      setup[1] = (*rx_fifo);
      break;
    }

    case GRXSTS_PKTSTS_SETUP_DONE: {
      // Pop this word causes the Setup interrupt
      epout->doeptsiz |= (3 << DOEPTSIZ_STUPCNT_Pos);
      epout->doepint = DOEPINT_SETUP | DOEPINT_STPKTRX; // Clear SETUP interrupt, required for core to re-write this control word
      if (edpt_is_enabled(&dwc2->epin[0])) {
        edpt_disable(rhport, 0x80, false, true);
      }
      dcd_event_setup_received(rhport, setup_buffer_data, true);
      break;
    }

    case GRXSTS_PKTSTS_RX_DATA: {
      // Out packet received
      const uint16_t byte_count = grxstsp.byte_count;
      xfer_ctl_t* xfer = XFER_CTL_BASE(epnum, TUSB_DIR_OUT);

      if (byte_count != 0) {
        // Read packet off RxFIFO. The core takes a full packet whatever the transfer has left: keep what fits, drain
        // the rest
        const uint16_t xact_len = tu_min16(byte_count, xfer->rx_remaining);
        if (xact_len > 0) {
          {
            usb_fifo_read(rx_fifo,xfer->buffer,xact_len);
            xfer->buffer += xact_len;
          }
          xfer->rx_remaining -= xact_len;
        }
        for (uint16_t count = (uint16_t) tu_round_up(xact_len, sizeof(uint32_t)); count < byte_count;
             count += sizeof(uint32_t)) {
          (void) *rx_fifo;
        }
      }

      // short packet (including ZLP when byte_count == 0) ends the transfer: report what was stored, not
      // total_len - XFRSIZ, which wraps on a packet longer than the transfer has left. EP0 also never armed its pending
      // bytes
      if (byte_count < xfer->max_size) {
        xfer->total_len -= xfer->rx_remaining;
        if (epnum == 0) {
          xfer->total_len -= _dcd_data.ep0_pending[TUSB_DIR_OUT];
          _dcd_data.ep0_pending[TUSB_DIR_OUT] = 0;
        }
      }
      break;
    }

    case GRXSTS_PKTSTS_RX_COMPLETE: {
      // Pop this word causes the xfer complete interrupt
      const uint32_t doepint = epout->doepint;
      epout->doepint = DOEPINT_XFRC;

      // v3.10a quirk (see top of function): the extra RX_COMPLETE flagged with Setup Packet Received (STPKTRX) or
      // Status Phase Received for control write (STSPHSRX) is not a real OUT completion. Drop it
      if (quirk_v310a) {
        if (doepint & (DOEPINT_STPKTRX | DOEPINT_STSPHSRX)) {
          epout->doepint = DOEPINT_STPKTRX | DOEPINT_STSPHSRX;
          break;
        }
      }

      xfer_ctl_t* xfer = XFER_CTL_BASE(epnum, TUSB_DIR_OUT);
      if (epnum == 0 && _dcd_data.ep0_pending[TUSB_DIR_OUT] > 0) {
        // EP0 can only handle one packet, schedule another packet to be received.
        edpt_schedule_packets(rhport, 0, TUSB_DIR_OUT);
      } else {
        dcd_event_xfer_complete(rhport, epnum, xfer->total_len, XFER_RESULT_SUCCESS, true);
      }
      break;
    }

    default: break; // nothing to do
  }
}

static void handle_epin_slave(uint8_t rhport, uint8_t epnum, dwc2_diepint_t diepint_bm) {
  dwc2_regs_t* dwc2 = DWC2_REG(rhport);
  dwc2_dep_t* epin = &dwc2->epin[epnum];
  xfer_ctl_t* xfer = XFER_CTL_BASE(epnum, TUSB_DIR_IN);

  if (diepint_bm.xfer_complete) {
    if ((epnum == 0) && (0 != _dcd_data.ep0_pending[TUSB_DIR_IN])) {
      // EP0 can only handle one packet. Schedule another packet to be transmitted.
      usbd_spin_lock(true);
      edpt_schedule_packets(rhport, epnum, TUSB_DIR_IN);
      usbd_spin_unlock(true);
    } else {
      dcd_event_xfer_complete(rhport, epnum | TUSB_DIR_IN_MASK, xfer->total_len, XFER_RESULT_SUCCESS, true);
    }
  }

  // TX FIFO empty bit is read-only. It will only be cleared by hardware when written bytes is more than
  // - 64 bytes or
  // - Half/Empty of TX FIFO size (configured by GAHBCFG.TXFELVL)
  if (diepint_bm.txfifo_empty && tu_bit_test(dwc2->diepempmsk, epnum)) {
    // No interleaving with another core's TX FIFO write (Programming Guide v4.20a 1.1.2.1); also guards tsiz vs re-arm
    usbd_spin_lock(true);
    epin_write_tx_fifo(dwc2, epnum);

    // Turn off TXFE if all bytes are written
    dwc2_ep_tsize_t tsiz = {.value = epin->tsiz};
    if (tsiz.xfer_size == 0) {
      dwc2->diepempmsk &= ~(1u << epnum);
    }
    usbd_spin_unlock(true);
  }
}

static void handle_ep_irq(uint8_t rhport, uint8_t dir) {
  dwc2_regs_t* dwc2 = DWC2_REG(rhport);
  const uint8_t ep_count = dwc2_ep_count(dwc2);
  const uint8_t daint_offset = (dir == TUSB_DIR_IN) ? DAINT_IEPINT_Pos : DAINT_OEPINT_Pos;
  dwc2_dep_t* ep_base = &dwc2->ep[dir == TUSB_DIR_IN ? 0 : 1][0];

  // DAINT for a given EP clears when DEPINTx is cleared.
  // EPINT will be cleared when DAINT bits are cleared.
  for (uint8_t epnum = 0; epnum < ep_count; epnum++) {
    if (tu_bit_test(dwc2->daint,daint_offset + epnum)) {
      dwc2_dep_t* epout = &ep_base[epnum];
      union {
        uint32_t value;
        dwc2_diepint_t diepint_bm;
        dwc2_doepint_t doepint_bm;
      } intr;
      intr.value = epout->intr;

      epout->intr = intr.value; // Clear interrupt //-V::2584::{otg_int}

      if (dir == TUSB_DIR_IN) handle_epin_slave(rhport, epnum, intr.diepint_bm);
    }
  }
}

/* Interrupt Hierarchy
                 DIEPINT  DIEPINT
                    \       /
                     \     /
                      DAINT
                     /     \
                    /       \
     GINTSTS:    OEPInt    IEPInt | USBReset | EnumDone | USBSusp | WkUpInt | OTGInt | SOF | RXFLVL

  Note: when OTG_MULTI_PROC_INTRPT = 1, Device Each endpoint interrupt deachint/deachmsk/diepeachmsk/doepeachmsk
  are combined to generate dedicated interrupt line for each endpoint.
 */
void dcd_int_handler(uint8_t rhport) {
  dwc2_regs_t* dwc2 = DWC2_REG(rhport);
  const uint32_t gintmask = dwc2->gintmsk;
  const uint32_t gintsts = dwc2->gintsts & gintmask;

  if (gintsts & GINTSTS_USBRST) {
    // USBRST is start of reset.
    dwc2->gintsts = GINTSTS_USBRST;

    usbd_spin_lock(true);
    handle_bus_reset(rhport);
    usbd_spin_unlock(true);
  }

  if (gintsts & GINTSTS_ENUMDNE) {
    // ENUMDNE is the end of reset where speed of the link is detected
    dwc2->gintsts = GINTSTS_ENUMDNE;
    // There may be a pending suspend event, so we clear it first
    dwc2->gintsts = GINTSTS_USBSUSP;
    usbd_spin_lock(true);
    dwc2->gintmsk |= GINTMSK_USBSUSPM;
    usbd_spin_unlock(true);
    handle_enum_done(rhport);
  }

  if (gintsts & GINTSTS_USBSUSP) {
    dwc2->gintsts = GINTSTS_USBSUSP;
    // A pending suspend interrupt can outlive the bus suspend condition.
    if (dwc2->dsts & DSTS_SUSPSTS) {
      usbd_spin_lock(true);
      dwc2->gintmsk &= ~GINTMSK_USBSUSPM;
      usbd_spin_unlock(true);
      dcd_event_bus_signal(rhport, DCD_EVENT_SUSPEND, true);
    }
  }

  if (gintsts & GINTSTS_WKUINT) {
    dwc2->gintsts = GINTSTS_WKUINT;
    usbd_spin_lock(true);
    dwc2->gintmsk |= GINTMSK_USBSUSPM;
    usbd_spin_unlock(true);
    dcd_event_bus_signal(rhport, DCD_EVENT_RESUME, true);
  }

  if (gintsts & GINTSTS_OTGINT) {
    // OTG INT bit is read-only
    const uint32_t otg_int = dwc2->gotgint;

    if (otg_int & GOTGINT_SEDET) {
      usbd_spin_lock(true);
      dwc2->gintmsk &= ~GINTMSK_OTGINT;
      usbd_spin_unlock(true);
      dcd_event_bus_signal(rhport, DCD_EVENT_UNPLUGGED, true);
    }

    dwc2->gotgint = otg_int;
  }

  if(gintsts & GINTSTS_SOF && dwc2->gintmsk & GINTMSK_SOFM) {
    dwc2->gintsts = GINTSTS_SOF;
    usbd_spin_lock(true);
    dwc2->gintmsk |= GINTMSK_USBSUSPM;
    const uint32_t frame = (dwc2->dsts & DSTS_FNSOF) >> DSTS_FNSOF_Pos;

    // Disable SOF interrupt if SOF was not explicitly enabled since SOF was used for remote wakeup detection
    if (!_dcd_data.sof_en) {
      dwc2->gintmsk &= ~GINTMSK_SOFM;
    }
    usbd_spin_unlock(true);

    dcd_event_sof(rhport, frame, true);
  }

  // IN endpoint interrupt handling.
  if (gintsts & GINTSTS_IEPINT) {
    // IEPINT bit read-only, clear using DIEPINTn
    handle_ep_irq(rhport, TUSB_DIR_IN);
  }

  // RxFIFO non-empty interrupt handling.
  if (gintsts & GINTSTS_RXFLVL) {
    // RXFLVL bit is read-only
    usbd_spin_lock(true);
    dwc2->gintmsk &= ~GINTMSK_RXFLVLM; // disable RXFLVL interrupt while reading
    usbd_spin_unlock(true);

    do {
      handle_rxflvl_irq(rhport); // read all packets
    } while(dwc2->gintsts & GINTSTS_RXFLVL);

    usbd_spin_lock(true);
    dwc2->gintmsk |= GINTMSK_RXFLVLM;
    usbd_spin_unlock(true);
  }

}
